#include <rclcpp/rclcpp.hpp>
#include <robot_interfaces/msg/robot_state.hpp>
#include <robot_interfaces/msg/target.hpp>
#include <robot_interfaces/action/collect.hpp>
#include <geometry_msgs/msg/transform_stamped.hpp>
#include <tf2_ros/transform_broadcaster.h>
#include <rclcpp_action/rclcpp_action.hpp>
#include <Eigen/Dense>
#include "robot_tracker/kalman_filter.hpp"

using namespace std::chrono_literals;

class TrackerNode : public rclcpp::Node {
public:
  using RobotState = robot_interfaces::msg::RobotState;
  using TargetMsg = robot_interfaces::msg::Target;
  using Collect = robot_interfaces::action::Collect;
  using GoalHandleCollect = rclcpp_action::ClientGoalHandle<Collect>;

  TrackerNode() : Node("tracker_node"),
    tf_broadcaster_(std::make_shared<tf2_ros::TransformBroadcaster>(this)),
    static_start_time_(0),
    collected_(false)
  {
    // Declare/Get parameters
    target_frame_ = this->declare_parameter<std::string>("target_frame", "target_link");
    double process_var = this->declare_parameter<double>("filter_process_variance", 0.01);
    double meas_var = this->declare_parameter<double>("filter_measurement_variance", 0.1);
    static_vel_threshold_ = this->declare_parameter<double>("static_vel_threshold", 0.05);
    static_time_required_ = this->declare_parameter<double>("static_time_required", 1.0);

    kf_ = std::make_shared<KalmanFilter2D>(0.01, process_var, meas_var);

    // last observation time for dt calculation
    last_obs_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());

    sub_observed_ = this->create_subscription<RobotState>(
      "robot_sensor/observed", 10,
      std::bind(&TrackerNode::observed_callback, this, std::placeholders::_1)
    );

    pub_target_ = this->create_publisher<TargetMsg>("robot_tracker/target", 10);

    collect_client_ = rclcpp_action::create_client<Collect>(this, "robot_controller/collect");

    timer_ = this->create_wall_timer(
      10ms, std::bind(&TrackerNode::timer_callback, this)
    );
  }

private:
  // ROS interface
  rclcpp::Subscription<RobotState>::SharedPtr sub_observed_;
  rclcpp::Publisher<TargetMsg>::SharedPtr pub_target_;
  std::shared_ptr<tf2_ros::TransformBroadcaster> tf_broadcaster_;
  rclcpp_action::Client<Collect>::SharedPtr collect_client_;
  rclcpp::TimerBase::SharedPtr timer_;

  // Kalman filter
  std::shared_ptr<KalmanFilter2D> kf_;

  // Params
  std::string target_frame_;
  double static_vel_threshold_;
  double static_time_required_;

  // State
  rclcpp::Time static_start_time_;
  bool collected_;
  rclcpp::Time last_obs_time_;

  void observed_callback(const RobotState::SharedPtr msg) {
    Eigen::Vector2d meas(msg->x, msg->y);
    // Use message timestamp to compute dt between measurements
    rclcpp::Time t = msg->header.stamp;
    if (last_obs_time_.nanoseconds() == 0) {
      // first measurement: initialize filter
      kf_->initialize(meas);
      last_obs_time_ = t;
      return;
    }
    double dt = (t - last_obs_time_).seconds();
    if (dt <= 0.0) dt = 0.01; // fallback to default small dt
    kf_->set_dt(dt);
    kf_->predict();
    kf_->update(meas);
    last_obs_time_ = t;
  }

  void timer_callback() {
    auto state = kf_->state();
    double x = state(0), y = state(1), vx = state(2), vy = state(3);

    // Publish target state
    TargetMsg target;
    target.x = x;
    target.y = y;
    target.vx = vx;
    target.vy = vy;
    target.header.stamp = this->now();
    target.header.frame_id = "world";
    pub_target_->publish(target);

    // Broadcast TF for target_link
    geometry_msgs::msg::TransformStamped tf_msg;
    tf_msg.header.stamp = this->now();
    tf_msg.header.frame_id = "world";
    tf_msg.child_frame_id = target_frame_;
    tf_msg.transform.translation.x = x;
    tf_msg.transform.translation.y = y;
    tf_msg.transform.translation.z = 0.0;
    tf_msg.transform.rotation.x = 0.0;
    tf_msg.transform.rotation.y = 0.0;
    tf_msg.transform.rotation.z = 0.0;
    tf_msg.transform.rotation.w = 1.0;
    tf_broadcaster_->sendTransform(tf_msg);

    // 静止判定与回收
    double speed = std::hypot(vx, vy);
    if (speed < static_vel_threshold_) {
      if (static_start_time_.nanoseconds() == 0)
        static_start_time_ = this->now();
      else if ((this->now() - static_start_time_).seconds() > static_time_required_ && !collected_) {
        send_collect_goal(x, y);
        collected_ = true;
      }
    } else {
      static_start_time_ = rclcpp::Time(0, 0, this->get_clock()->get_clock_type());
    }
  }

  void send_collect_goal(double x, double y) {
    auto goal_msg = Collect::Goal();
    goal_msg.target.x = x;
    goal_msg.target.y = y;
    RCLCPP_INFO(this->get_logger(), "目标静止，发起回收动作: x=%.2f, y=%.2f", x, y);

    if (!collect_client_->wait_for_action_server(2s)) {
      RCLCPP_WARN(this->get_logger(), "Collect action server not available");
      return;
    }
    collect_client_->async_send_goal(goal_msg);
  }

};

int main(int argc, char **argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<TrackerNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}