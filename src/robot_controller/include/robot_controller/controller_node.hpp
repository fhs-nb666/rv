#pragma once
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include "robot_interfaces/action/collect.hpp"
#include "tf2_ros/transform_broadcaster.h"
#include "geometry_msgs/msg/transform_stamped.hpp"
#include <memory>
#include "robot_interfaces/msg/target.hpp"


class ControllerNode : public rclcpp::Node
{
public:
    ControllerNode();

private:
    rclcpp::TimerBase::SharedPtr timer_;
    rclcpp::CallbackGroup::SharedPtr action_srv_cb_group_;
    rclcpp_action::Server<robot_interfaces::action::Collect>::SharedPtr action_server_;

    std::shared_ptr<tf2_ros::TransformBroadcaster> tf_broadcaster_;

    double micro_robot_speed_; // 3.0 m/s or configurable

    // publish collected target when collect action finishes successfully
    rclcpp::Publisher<robot_interfaces::msg::Target>::SharedPtr collect_done_pub_;
    // publish when a collect action starts so other nodes can pause if needed
    rclcpp::Publisher<robot_interfaces::msg::Target>::SharedPtr collect_started_pub_;

    // 回收微型机器人的任务处理
    rclcpp_action::GoalResponse handle_goal(
        const rclcpp_action::GoalUUID & uuid,
        std::shared_ptr<const robot_interfaces::action::Collect::Goal> goal);
    rclcpp_action::CancelResponse handle_cancel(
        const std::shared_ptr<rclcpp_action::ServerGoalHandle<robot_interfaces::action::Collect>> goal_handle);
    void handle_accepted(
        const std::shared_ptr<rclcpp_action::ServerGoalHandle<robot_interfaces::action::Collect>> goal_handle);
};