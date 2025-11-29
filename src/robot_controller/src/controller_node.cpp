// Merged implementation (uses shared_ptr for feedback/result and goal->target)
#include "robot_controller/controller_node.hpp"
#include <thread>
#include <cmath>

ControllerNode::ControllerNode() : Node("controller_node")
{
    micro_robot_speed_ = declare_parameter<double>("micro_robot_speed", 3.0);

    tf_broadcaster_ = std::make_shared<tf2_ros::TransformBroadcaster>(this);

    collect_done_pub_ = this->create_publisher<robot_interfaces::msg::Target>(
        "robot_controller/collect_done", 10);
    collect_started_pub_ = this->create_publisher<robot_interfaces::msg::Target>(
        "robot_controller/collect_started", 10);

    action_srv_cb_group_ = this->create_callback_group(rclcpp::CallbackGroupType::MutuallyExclusive);

    using namespace std::placeholders;
    action_server_ = rclcpp_action::create_server<robot_interfaces::action::Collect>(
        this,
        "robot_controller/collect",
        std::bind(&ControllerNode::handle_goal, this, _1, _2),
        std::bind(&ControllerNode::handle_cancel, this, _1),
        std::bind(&ControllerNode::handle_accepted, this, _1));
}

rclcpp_action::GoalResponse ControllerNode::handle_goal(
    const rclcpp_action::GoalUUID &uuid,
    std::shared_ptr<const robot_interfaces::action::Collect::Goal> goal)
{
    (void)uuid;
    RCLCPP_INFO(this->get_logger(), "Received Collect Goal: x=%f, y=%f", goal->target.x, goal->target.y);
    return rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
}

rclcpp_action::CancelResponse ControllerNode::handle_cancel(
    const std::shared_ptr<rclcpp_action::ServerGoalHandle<robot_interfaces::action::Collect>>)
{
    RCLCPP_INFO(this->get_logger(), "Cancel requested.");
    return rclcpp_action::CancelResponse::ACCEPT;
}

void ControllerNode::handle_accepted(
    const std::shared_ptr<rclcpp_action::ServerGoalHandle<robot_interfaces::action::Collect>> goal_handle)
{
    std::thread{[this, goal_handle]() {
        auto goal = goal_handle->get_goal();
        auto result_msg = std::make_shared<robot_interfaces::action::Collect::Result>();
        double target_x = goal->target.x;
        double target_y = goal->target.y;

        // publish collect-started so sensors can pause
        robot_interfaces::msg::Target start_msg;
        start_msg.x = target_x;
        start_msg.y = target_y;
        start_msg.vx = 0.0;
        start_msg.vy = 0.0;
        start_msg.header.stamp = this->now();
        start_msg.header.frame_id = "world";
        collect_started_pub_->publish(start_msg);

        double robot_x = 0.0;
        double robot_y = 0.0;
        double dt = 0.05; // 50ms update
        bool collected = false;

        while (rclcpp::ok()) {
            double dx = target_x - robot_x;
            double dy = target_y - robot_y;
            double dist = std::hypot(dx, dy);

            geometry_msgs::msg::TransformStamped t;
            t.header.stamp = this->now();
            t.header.frame_id = "base_link";
            t.child_frame_id = "micro_base_link";
            t.transform.translation.x = robot_x;
            t.transform.translation.y = robot_y;
            t.transform.translation.z = 0.0;
            t.transform.rotation.w = 1.0;
            t.transform.rotation.x = 0.0;
            t.transform.rotation.y = 0.0;
            t.transform.rotation.z = 0.0;
            tf_broadcaster_->sendTransform(t);

            auto feedback_msg = std::make_shared<robot_interfaces::action::Collect::Feedback>();
            feedback_msg->distance = dist;
            goal_handle->publish_feedback(feedback_msg);

            if (dist < 0.5) {
                collected = true;
                break;
            }
            double move_dist = micro_robot_speed_ * dt;
            if (dist < move_dist) move_dist = dist;
            robot_x += dx / dist * move_dist;
            robot_y += dy / dist * move_dist;

            if (goal_handle->is_canceling()) {
                result_msg->success = false;
                goal_handle->canceled(result_msg);
                RCLCPP_INFO(this->get_logger(), "Collect canceled.");
                return;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(int(dt*1000)));
        }
        result_msg->success = collected;
        if (collected) {
            // publish collected target so solver can re-enable firing
            robot_interfaces::msg::Target done_msg;
            done_msg.x = target_x;
            done_msg.y = target_y;
            done_msg.vx = 0.0;
            done_msg.vy = 0.0;
            done_msg.header.stamp = this->now();
            done_msg.header.frame_id = "world";
            collect_done_pub_->publish(done_msg);

            goal_handle->succeed(result_msg);
            RCLCPP_INFO(this->get_logger(), "Collect succeeded: micro robot at x = %.2f, y = %.2f", robot_x, robot_y);
        } else {
            goal_handle->abort(result_msg);
            RCLCPP_WARN(this->get_logger(), "Collect aborted.");
        }
    }}.detach();
}

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    auto node = std::make_shared<ControllerNode>();
    rclcpp::spin(node);
    rclcpp::shutdown();
    return 0;
}