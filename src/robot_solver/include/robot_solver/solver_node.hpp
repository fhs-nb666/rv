#pragma once
#include <rclcpp/rclcpp.hpp>
#include "robot_interfaces/msg/target.hpp"
#include "robot_interfaces/msg/control.hpp"
#include "robot_interfaces/srv/set_mode.hpp"

class SolverNode : public rclcpp::Node
{
public:
    SolverNode();

private:
    void target_callback(const robot_interfaces::msg::Target::SharedPtr msg);
    void set_mode_callback(
        const std::shared_ptr<robot_interfaces::srv::SetMode::Request> request,
        std::shared_ptr<robot_interfaces::srv::SetMode::Response> response);

    rclcpp::Subscription<robot_interfaces::msg::Target>::SharedPtr target_sub_;
    rclcpp::Publisher<robot_interfaces::msg::Control>::SharedPtr control_pub_;
    rclcpp::Service<robot_interfaces::srv::SetMode>::SharedPtr mode_srv_;

    double bullet_speed_;
    std::string hit_mode_;
};