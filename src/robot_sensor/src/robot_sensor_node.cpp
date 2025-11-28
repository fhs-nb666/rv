#include "rclcpp/rclcpp.hpp"
#include "robot_interfaces/msg/robot_state.hpp"
#include "robot_interfaces/msg/target.hpp"
#include "geometry_msgs/msg/transform_stamped.hpp"
#include "tf2_ros/transform_broadcaster.h"
#include "ament_index_cpp/get_package_share_directory.hpp"
#include "robot_interfaces/action/collect.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include <fstream>
#include <vector>
#include <sstream>
#include <string>
#include <memory>

class RobotSensorNode : public rclcpp::Node {
public:
    RobotSensorNode() : Node("robot_sensor_node"), idx_(0) {
        declare_parameter<std::string>("data_file_path", "data/sensor_data_straight.txt");
        declare_parameter<double>("frequency", 100.0);
        declare_parameter<std::string>("observation_frame", "base_link");
        declare_parameter<std::string>("world_frame", "world");
        declare_parameter<std::string>("base_frame", "base_link");
        declare_parameter<std::string>("target_frame", "target_link");
        declare_parameter<bool>("loop", true);

        file_ = get_parameter("data_file_path").as_string();
        freq_ = get_parameter("frequency").as_double();
        obs_frame_ = get_parameter("observation_frame").as_string();
        world_frame_ = get_parameter("world_frame").as_string();
        base_frame_ = get_parameter("base_frame").as_string();
        target_frame_ = get_parameter("target_frame").as_string();
        loop_ = get_parameter("loop").as_bool();

        // Try to read provided path. If it's a relative path, also try package's data dir.
        if (!read_data(file_)) {
            // If file_ is not absolute, try package share data directory
            if (!file_.empty() && file_[0] != '/') {
                try {
                    std::string share = ament_index_cpp::get_package_share_directory("robot_sensor");
                    std::string candidate = share + "/data/" + file_;
                    RCLCPP_INFO(get_logger(), "尝试从 package share 打开数据文件：%s", candidate.c_str());
                    if (read_data(candidate)) {
                        file_ = candidate;
                    } else {
                        RCLCPP_ERROR(get_logger(), "数据文件读取失败：%s", file_.c_str());
                        return;
                    }
                } catch (const std::exception & e) {
                    RCLCPP_ERROR(get_logger(), "无法定位 package share 目录: %s", e.what());
                    RCLCPP_ERROR(get_logger(), "数据文件读取失败：%s", file_.c_str());
                    return;
                }
            } else {
                RCLCPP_ERROR(get_logger(), "数据文件读取失败：%s", file_.c_str());
                return;
            }
        }
        RCLCPP_INFO(get_logger(), "成功读取 %zu 条数据", data_.size());

        pub_ = create_publisher<robot_interfaces::msg::RobotState>("robot_sensor/observed", 10);
        tf_broadcaster_ = std::make_shared<tf2_ros::TransformBroadcaster>(*this);

        // subscribe to collect start/done to pause/resume publishing
        collect_started_sub_ = create_subscription<robot_interfaces::msg::Target>(
            "robot_controller/collect_started", 10,
            std::bind(&RobotSensorNode::collect_started_cb, this, std::placeholders::_1));
        collect_done_sub_ = create_subscription<robot_interfaces::msg::Target>(
            "robot_controller/collect_done", 10,
            std::bind(&RobotSensorNode::collect_done_cb, this, std::placeholders::_1));

        // subscribe to solver hit messages; on hit, publish a sensor observation and send collect goal
        hit_sub_ = create_subscription<robot_interfaces::msg::Target>(
            "/robot_solver/hit", 10,
            std::bind(&RobotSensorNode::hit_cb, this, std::placeholders::_1));

        // create collect action client
        collect_client_ = rclcpp_action::create_client<robot_interfaces::action::Collect>(
            this, "robot_controller/collect");

        paused_ = false;
        stopped_ = false;

        timer_ = create_wall_timer(std::chrono::duration<double>(1.0 / freq_), std::bind(&RobotSensorNode::timer_callback, this));
    }

private:
    bool read_data(const std::string& file) {
        std::ifstream fin(file);
        if (!fin.is_open()) {
            RCLCPP_ERROR(get_logger(), "无法打开文件：%s", file.c_str());
            return false;
        }
        std::string line;
        while (std::getline(fin, line)) {
            std::istringstream iss(line);
            double x, y;
            if (iss >> x >> y) data_.emplace_back(x, y);
        }
        return !data_.empty();
    }

    void timer_callback() {
        if (paused_ || stopped_) return;
        if (idx_ >= data_.size()) {
            if (loop_) {
                idx_ = 0;
                RCLCPP_INFO(get_logger(), "数据循环重新开始");
            } else {
                RCLCPP_INFO(get_logger(), "数据发布完成，停止");
                timer_->cancel();
                return;
            }
        }
        double x = data_[idx_].first;
        double y = data_[idx_].second;
        rclcpp::Time now = get_clock()->now();

        // 话题发布
        robot_interfaces::msg::RobotState msg;
        msg.header.stamp = now;
        msg.header.frame_id = obs_frame_;
        msg.x = x;
        msg.y = y;
        pub_->publish(msg);

        // TF world->base_link
        geometry_msgs::msg::TransformStamped t1;
        t1.header.stamp = now;
        t1.header.frame_id = world_frame_;
        t1.child_frame_id = base_frame_;
        t1.transform.translation.x = 0;
        t1.transform.translation.y = 0;
        t1.transform.translation.z = 0;
        t1.transform.rotation.x = 0;
        t1.transform.rotation.y = 0;
        t1.transform.rotation.z = 0;
        t1.transform.rotation.w = 1;
        tf_broadcaster_->sendTransform(t1);

        // TF base_link->target_link
        geometry_msgs::msg::TransformStamped t2;
        t2.header.stamp = now;
        t2.header.frame_id = base_frame_;
        t2.child_frame_id = target_frame_;
        t2.transform.translation.x = x;
        t2.transform.translation.y = y;
        t2.transform.translation.z = 0;
        t2.transform.rotation.x = 0;
        t2.transform.rotation.y = 0;
        t2.transform.rotation.z = 0;
        t2.transform.rotation.w = 1;
        tf_broadcaster_->sendTransform(t2);

        idx_++;
        if (idx_ % 200 == 0) {
            double progress = 100.0 * idx_ / data_.size();
            RCLCPP_INFO(get_logger(), "发布进度：%.1f%% (%zu/%zu)", progress, idx_, data_.size());
        }
    }

    void collect_started_cb(const robot_interfaces::msg::Target::SharedPtr msg) {
        (void)msg;
        paused_ = true;
        RCLCPP_INFO(get_logger(), "收到回收开始，暂停传感器发布");
    }

    void collect_done_cb(const robot_interfaces::msg::Target::SharedPtr msg) {
        (void)msg;
        // After collect completes, stop publishing permanently
        paused_ = true;
        stopped_ = true;
        if (timer_) {
            timer_->cancel();
        }
        RCLCPP_INFO(get_logger(), "收到回收完成，停止传感器发布");
    }

    void hit_cb(const robot_interfaces::msg::Target::SharedPtr msg) {
        // publish a single RobotState observation at the hit location
        robot_interfaces::msg::RobotState rs;
        rs.header.stamp = this->now();
        rs.header.frame_id = obs_frame_;
        rs.x = msg->x;
        rs.y = msg->y;
        pub_->publish(rs);
        RCLCPP_INFO(get_logger(), "收到 hit，发布传感器观测 x=%.3f y=%.3f 并触发回收", msg->x, msg->y);

        // send collect action goal
        if (!collect_client_->wait_for_action_server(std::chrono::seconds(2))) {
            RCLCPP_WARN(get_logger(), "Collect action server 未可用，无法发送目标");
            return;
        }

        auto goal_msg = robot_interfaces::action::Collect::Goal();
        goal_msg.target.x = msg->x;
        goal_msg.target.y = msg->y;

        using CollectAction = robot_interfaces::action::Collect;
        using GoalHandleCollect = rclcpp_action::ClientGoalHandle<CollectAction>;

        rclcpp_action::Client<CollectAction>::SendGoalOptions options;

        options.goal_response_callback = [this](std::shared_ptr<GoalHandleCollect> goal_handle) {
            if (!goal_handle) {
                RCLCPP_WARN(this->get_logger(), "Collect 目标被拒绝");
            } else {
                RCLCPP_INFO(this->get_logger(), "Collect 目标已接受");
            }
        };

        options.feedback_callback = [](GoalHandleCollect::SharedPtr, const std::shared_ptr<const CollectAction::Feedback> feedback) {
            (void)feedback;
        };

        options.result_callback = [this](const GoalHandleCollect::WrappedResult & result) {
            using ResultCode = rclcpp_action::ResultCode;
            if (result.code == ResultCode::SUCCEEDED) {
                if (result.result) {
                    RCLCPP_INFO(this->get_logger(), "Collect 动作完成: success=%s", result.result->success ? "true" : "false");
                }
            } else if (result.code == ResultCode::ABORTED) {
                RCLCPP_WARN(this->get_logger(), "Collect 动作被中止");
            } else if (result.code == ResultCode::CANCELED) {
                RCLCPP_WARN(this->get_logger(), "Collect 动作被取消");
            }
        };

        collect_client_->async_send_goal(goal_msg, options);
    }

    std::string file_;
    double freq_;
    bool loop_;
    std::string obs_frame_, world_frame_, base_frame_, target_frame_;
    std::vector<std::pair<double, double>> data_;
    size_t idx_;
    rclcpp::Publisher<robot_interfaces::msg::RobotState>::SharedPtr pub_;
    rclcpp::Subscription<robot_interfaces::msg::Target>::SharedPtr hit_sub_;
    rclcpp_action::Client<robot_interfaces::action::Collect>::SharedPtr collect_client_;
    rclcpp::Subscription<robot_interfaces::msg::Target>::SharedPtr collect_started_sub_;
    rclcpp::Subscription<robot_interfaces::msg::Target>::SharedPtr collect_done_sub_;
    bool paused_;
    bool stopped_;
    std::shared_ptr<tf2_ros::TransformBroadcaster> tf_broadcaster_;
    rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char** argv) {
    rclcpp::init(argc, argv);
    auto node = std::make_shared<RobotSensorNode>();
    rclcpp::spin(node);
    rclcpp::shutdown();
    return 0;
}