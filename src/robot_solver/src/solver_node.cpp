#include "robot_solver/solver_node.hpp"
#include <cmath>
#include <memory>
#include <string>

SolverNode::SolverNode() : Node("solver_node")
{
    bullet_speed_ = declare_parameter<double>("bullet_speed", 20.0);
    hit_mode_ = declare_parameter<std::string>("hit_mode", "Positive"); // or "Passive"
    min_fire_interval_ = declare_parameter<double>("min_fire_interval", 0.5);
    last_fire_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
    fire_radius_ = declare_parameter<double>("fire_radius", 0.25);
    fire_cooldown_ = declare_parameter<double>("fire_cooldown", 1.0);
    bool start_can_shoot = declare_parameter<bool>("start_can_shoot", false);
    can_shoot_.store(start_can_shoot);
    stopped_.store(false);
    random_fire_enabled_ = declare_parameter<bool>("random_fire_enabled", false);
    random_fire_delay_max_ = declare_parameter<double>("random_fire_delay_max", 5.0);
    std::random_device rd;
    rng_.seed(rd());
    RCLCPP_INFO(this->get_logger(), "Parameter start_can_shoot=%s", start_can_shoot ? "true" : "false");
    

    target_sub_ = create_subscription<robot_interfaces::msg::Target>(
        "/robot_tracker/target", 10,
        std::bind(&SolverNode::target_callback, this, std::placeholders::_1));

    control_pub_ = create_publisher<robot_interfaces::msg::Control>(
        "/robot_solver/control", 10);

    // publisher to announce predicted hit points after firing (simulated bullet)
    hit_pub_ = create_publisher<robot_interfaces::msg::Target>(
        "/robot_solver/hit", 10);

    mode_srv_ = create_service<robot_interfaces::srv::SetMode>(
        "/robot_solver/set_mode",
        std::bind(&SolverNode::set_mode_callback, this,
                  std::placeholders::_1, std::placeholders::_2));

    // subscribe to controller's collect-done notification so solver can re-enable shooting
    collect_done_sub_ = create_subscription<robot_interfaces::msg::Target>(
        "/robot_controller/collect_done", 10,
        std::bind(&SolverNode::collect_done_callback, this, std::placeholders::_1));

    // runtime enable/disable firing via a Bool topic
    enable_sub_ = create_subscription<std_msgs::msg::Bool>(
        "/robot_solver/enable_fire", 10,
        [this](const std_msgs::msg::Bool::SharedPtr msg) {
            bool v = msg->data;
            RCLCPP_INFO(this->get_logger(), "/robot_solver/enable_fire => %s", v ? "true" : "false");
            can_shoot_.store(v);
            if (!v) {
                // if disabled, also mark stopped_ false? keep stopped_ separate
            }
        });
}

void SolverNode::collect_done_callback(const robot_interfaces::msg::Target::SharedPtr msg)
{
    (void)msg;
    // a collect finished — stop further shooting and mark node stopped
    RCLCPP_INFO(this->get_logger(), "Received collect completion; stopping solver (no more firing)");
    can_shoot_.store(false);
    stopped_.store(true);
}

void SolverNode::target_callback(const robot_interfaces::msg::Target::SharedPtr msg)
{
    if (stopped_.load()) {
        // Node has been instructed to stop after collect; ignore incoming targets
        return;
    }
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

    // Debug: log prediction and decision variables
    RCLCPP_DEBUG(this->get_logger(), "Predicted impact (x=%.4f, y=%.4f), pred_dist=%.4f, angle=%.2f", pred_x, pred_y, pred_dist, angle);

    // -----------------------------------
    // 2. 判断 passive/positive 模式
    // -----------------------------------
    // Check mode constraints (Passive/Positive)
    bool mode_allowed = true;
    if (hit_mode_ == "Passive") {
        double first_angle = std::atan2(msg->y, msg->x) * 180.0 / M_PI;
        if (std::abs(angle - first_angle) > 10.0) {
            mode_allowed = false;
        }
    }

    // -----------------------------------
    // 3. 命中判定（使用参数 fire_radius_ + cooldown gating）
    // -----------------------------------
    bool should_fire = mode_allowed && can_shoot_.load() && (pred_dist <= fire_radius_);
    RCLCPP_INFO(this->get_logger(), "mode_allowed=%s can_shoot=%s pred_dist=%.4f should_fire=%s",
                mode_allowed ? "true" : "false",
                can_shoot_.load() ? "true" : "false",
                pred_dist,
                should_fire ? "true" : "false");

    // -----------------------------------
    // 4. 发布 control 消息
    // -----------------------------------
    auto control_msg = robot_interfaces::msg::Control();
    control_msg.angle = angle;
    control_msg.distance = pred_dist;
    // message field is named 'fire' in Control.msg
    control_msg.fire = should_fire;

    control_pub_->publish(control_msg);

    // If firing is decided, simulate bullet flight and publish predicted hit after dt
    rclcpp::Time now = this->now();
    if (should_fire && (last_fire_time_.nanoseconds() == 0 || (now - last_fire_time_).seconds() >= min_fire_interval_)) {
        // Gate firing: once fired, disable further firing until collect completion is received
        last_fire_time_ = now;
        can_shoot_.store(false);

        double hit_x = pred_x;
        double hit_y = pred_y;
        double extra_delay = 0.0;
        if (random_fire_enabled_) {
            std::uniform_real_distribution<double> dist(0.0, random_fire_delay_max_);
            extra_delay = dist(rng_);
        }
        double sleep_seconds = dt + extra_delay;
        // capture pointer to stopped_ so the thread can bail out if node stopped
        auto stopped_ptr = &stopped_;
        // spawn a detached thread to wait and then publish hit (unless stopped)
        std::thread([hit_pub = hit_pub_, hit_x, hit_y, sleep_seconds, stopped_ptr]() {
            if (sleep_seconds > 0.0) {
                std::this_thread::sleep_for(std::chrono::duration<double>(sleep_seconds));
            }
            if (stopped_ptr && stopped_ptr->load()) {
                // node has been stopped; do not publish
                return;
            }
            robot_interfaces::msg::Target hit_msg;
            hit_msg.x = hit_x;
            hit_msg.y = hit_y;
            hit_msg.vx = 0.0;
            hit_msg.vy = 0.0;
            // avoid calling node->now() from detached thread; leave stamp zero or set externally
            hit_msg.header.stamp = rclcpp::Time(0);
            hit_msg.header.frame_id = "world";
            if (hit_pub) {
                hit_pub->publish(hit_msg);
            }
        }).detach();
    }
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