#include "robot_solver/solver_node.hpp"
#include <cmath>
#include <memory>
#include <string>

SolverNode::SolverNode() : Node("solver_node")
{
    bullet_speed_ = declare_parameter<double>("bullet_speed", 20.0);
    hit_mode_ = declare_parameter<std::string>("hit_mode", "Positive"); // or "Passive"

    target_sub_ = create_subscription<robot_interfaces::msg::Target>(
        "/robot_tracker/target", 10,
        std::bind(&SolverNode::target_callback, this, std::placeholders::_1));

    control_pub_ = create_publisher<robot_interfaces::msg::Control>(
        "/robot_solver/control", 10);

    mode_srv_ = create_service<robot_interfaces::srv::SetMode>(
        "/robot_solver/set_mode",
        std::bind(&SolverNode::set_mode_callback, this,
                  std::placeholders::_1, std::placeholders::_2));
}

void SolverNode::target_callback(const robot_interfaces::msg::Target::SharedPtr msg)
{
    // -----------------------------------
    // 1. 预测目标落点（线性匀速假设）
    // -----------------------------------
    // 机器人位置假定为原点(0,0)；你如有TF，可补充解析
    double dx = msg->x;
    double dy = msg->y;
    double dist = std::hypot(dx, dy);
    double dt = dist / bullet_speed_; // 子弹飞行时间

    double pred_x = msg->x + msg->vx * dt;
    double pred_y = msg->y + msg->vy * dt;

    double pred_dist = std::hypot(pred_x, pred_y);

    double angle = std::atan2(pred_y, pred_x) * 180.0 / M_PI; // 角度制

    // -----------------------------------
    // 2. 判断 passive/positive 模式
    // -----------------------------------
    bool can_shoot = true;
    if (hit_mode_ == "Passive") {
        // Passive：仅允许±10°范围
        double first_angle = std::atan2(msg->y, msg->x) * 180.0 / M_PI;
        if (std::abs(angle - first_angle) > 10.0) {
            can_shoot = false;
        }
    }

    // -----------------------------------
    // 3. 命中判定（半径 0.25m内）
    // -----------------------------------
    bool should_fire = can_shoot && (pred_dist <= 0.25);

    // -----------------------------------
    // 4. 发布 control 消息
    // -----------------------------------
    auto control_msg = robot_interfaces::msg::Control();
    control_msg.angle = angle;
    control_msg.distance = pred_dist;
    // message field is named 'fire' in Control.msg
    control_msg.fire = should_fire;

    control_pub_->publish(control_msg);
}

// 服务处理：动态切换模式
void SolverNode::set_mode_callback(
    const std::shared_ptr<robot_interfaces::srv::SetMode::Request> request,
    std::shared_ptr<robot_interfaces::srv::SetMode::Response> response)
{
    if (request->mode == "Positive" || request->mode == "Passive") {
        hit_mode_ = request->mode;
        response->success = true;
    } else {
        response->success = false;
    }
}

// main
int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    auto node = std::make_shared<SolverNode>();
    rclcpp::spin(node);
    rclcpp::shutdown();
    return 0;
}