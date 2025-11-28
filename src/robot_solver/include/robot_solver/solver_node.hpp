#pragma once
#include <rclcpp/rclcpp.hpp>
#include "robot_interfaces/msg/target.hpp"
#include <atomic>
#include "robot_interfaces/msg/control.hpp"
#include "robot_interfaces/srv/set_mode.hpp"
#include "std_msgs/msg/bool.hpp"
#include <random>

class SolverNode : public rclcpp::Node
{
public:
    SolverNode();

private:
    void target_callback(const robot_interfaces::msg::Target::SharedPtr msg);
    void collect_done_callback(const robot_interfaces::msg::Target::SharedPtr msg);
    void set_mode_callback(
        const std::shared_ptr<robot_interfaces::srv::SetMode::Request> request,
        std::shared_ptr<robot_interfaces::srv::SetMode::Response> response);

    rclcpp::Subscription<robot_interfaces::msg::Target>::SharedPtr target_sub_;
    rclcpp::Subscription<robot_interfaces::msg::Target>::SharedPtr collect_done_sub_;
    rclcpp::Publisher<robot_interfaces::msg::Control>::SharedPtr control_pub_;
    rclcpp::Publisher<robot_interfaces::msg::Target>::SharedPtr hit_pub_;
    rclcpp::Service<robot_interfaces::srv::SetMode>::SharedPtr mode_srv_;

    double bullet_speed_;
    std::string hit_mode_;
    rclcpp::Time last_fire_time_;
    double min_fire_interval_;
    double fire_radius_;
    // cooldown gating
    double fire_cooldown_;
    std::atomic<bool> can_shoot_;
    // when true, node should stop processing targets / sending messages
    std::atomic<bool> stopped_;
    // optional random firing behavior
    bool random_fire_enabled_;
    double random_fire_delay_max_;
    std::mt19937 rng_;
    rclcpp::Subscription<std_msgs::msg::Bool>::SharedPtr enable_sub_;
};