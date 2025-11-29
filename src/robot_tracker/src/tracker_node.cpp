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
    paused_(false),
    static_start_time_(0),
    collected_(false)
  {
    // Declare/Get parameters
    target_frame_ = this->declare_parameter<std::string>("target_frame", "target_link");
    double process_var = this->declare_parameter<double>("filter_process_variance", 0.01);
    double meas_var = this->declare_parameter<double>("filter_measurement_variance", 0.1);
    static_vel_threshold_ = this->declare_parameter<double>("static_vel_threshold", 0.05);
    static_time_required_ = this->declare_parameter<double>("static_time_required", 1.0);
    require_hit_to_collect_ = this->declare_parameter<bool>("require_hit_to_collect", true);
    hit_debounce_time_ = this->declare_parameter<double>("hit_debounce_time", 0.5);

    kf_ = std::make_shared<KalmanFilter2D>(0.01, process_var, meas_var);

    // last observation time for dt calculation
    last_obs_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
  
    // Pending collect after simulated hit: wait until target is static then collect
    awaiting_collect_after_hit_ = false;
    pending_collect_x_ = 0.0;
    pending_collect_y_ = 0.0;
    pending_static_start_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
    pending_max_wait_ = this->declare_parameter<double>("pending_max_wait", 10.0);

    sub_observed_ = this->create_subscription<RobotState>(
      "robot_sensor/observed", 10,
      std::bind(&TrackerNode::observed_callback, this, std::placeholders::_1)
    );

    // subscribe to controller collect start/done so tracker can freeze during collection
    collect_started_sub_ = this->create_subscription<TargetMsg>(
      "robot_controller/collect_started", 10,
      std::bind(&TrackerNode::collect_started_cb, this, std::placeholders::_1)
    );
    collect_done_sub_ = this->create_subscription<TargetMsg>(
      "robot_controller/collect_done", 10,
      std::bind(&TrackerNode::collect_done_cb, this, std::placeholders::_1)
    );


    pub_target_ = this->create_publisher<TargetMsg>("robot_tracker/target", 10);

    // subscribe to simulated hit notifications from solver
    hit_sub_ = this->create_subscription<TargetMsg>(
      "/robot_solver/hit", 10,
      std::bind(&TrackerNode::hit_callback, this, std::placeholders::_1)
    );

    collect_client_ = rclcpp_action::create_client<Collect>(this, "robot_controller/collect");

    timer_ = this->create_wall_timer(
      10ms, std::bind(&TrackerNode::timer_callback, this)
    );
  }

private:
  // ROS interface
  rclcpp::Subscription<RobotState>::SharedPtr sub_observed_;
  rclcpp::Publisher<TargetMsg>::SharedPtr pub_target_;
  rclcpp::Subscription<TargetMsg>::SharedPtr hit_sub_;
  rclcpp::Subscription<TargetMsg>::SharedPtr collect_started_sub_;
  rclcpp::Subscription<TargetMsg>::SharedPtr collect_done_sub_;
  std::shared_ptr<tf2_ros::TransformBroadcaster> tf_broadcaster_;
  rclcpp_action::Client<Collect>::SharedPtr collect_client_;
  rclcpp::TimerBase::SharedPtr timer_;

  // Kalman filter
  std::shared_ptr<KalmanFilter2D> kf_;

  // Params
  std::string target_frame_;
  double static_vel_threshold_;
  double static_time_required_;
  bool require_hit_to_collect_;

  // when true, tracker will freeze and publish stationary target (used during collect)
  bool paused_;

  // State
  rclcpp::Time static_start_time_;
  bool collected_;
  rclcpp::Time last_obs_time_;
  // Hit debounce
  rclcpp::Time last_hit_time_;
  double hit_debounce_time_;
  // Pending collect after simulated hit: wait until target is static then collect
  bool awaiting_collect_after_hit_;
  double pending_collect_x_;
  double pending_collect_y_;
  rclcpp::Time pending_static_start_time_;
  double pending_max_wait_; // optional cap to avoid waiting forever

  void observed_callback(const RobotState::SharedPtr msg) {
    if (paused_) return;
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
    // If paused (during collection), publish stationary velocities
    if (paused_) {
      vx = 0.0;
      vy = 0.0;
    }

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

      // 1) If a pending collect was requested by a simulated hit, wait for the tracked
      //    target to be static for `static_time_required_` before sending collect.
      if (awaiting_collect_after_hit_) {
        double speed = std::hypot(vx, vy);
        if (speed < static_vel_threshold_) {
          if (pending_static_start_time_.nanoseconds() == 0) {
            pending_static_start_time_ = this->now();
          } else if ((this->now() - pending_static_start_time_).seconds() > static_time_required_ && !collected_) {
            send_collect_goal(pending_collect_x_, pending_collect_y_);
            collected_ = true;
            awaiting_collect_after_hit_ = false;
            // reset pending timer
            pending_static_start_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
          }
        } else {
          // target moved — reset the static timer so we require a fresh static period
          pending_static_start_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
        }
        // Also optionally timeout pending collect after a maximum wait
        if (pending_static_start_time_.nanoseconds() != 0) {
          if ((this->now() - pending_static_start_time_).seconds() > pending_max_wait_) {
            RCLCPP_WARN(this->get_logger(), "Pending collect timed out after %.1fs", pending_max_wait_);
            awaiting_collect_after_hit_ = false;
            pending_static_start_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
          }
        }
      }

      // 2) legacy behaviour: if require_hit_to_collect_ is false, detect static and collect
      if (!require_hit_to_collect_) {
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
          // Target started moving again: allow future collect attempts
          collected_ = false;
        }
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
    // Prepare send goal options with callbacks to handle goal response, feedback and result
    rclcpp_action::Client<Collect>::SendGoalOptions options;

    options.goal_response_callback = [this](std::shared_ptr<GoalHandleCollect> goal_handle) {
      if (!goal_handle) {
        RCLCPP_ERROR(this->get_logger(), "Collect goal was rejected by server");
      } else {
        RCLCPP_INFO(this->get_logger(), "Collect goal accepted by server");
      }
    };

    options.feedback_callback = [this](GoalHandleCollect::SharedPtr, const std::shared_ptr<const Collect::Feedback> feedback) {
      if (feedback) {
        RCLCPP_INFO(this->get_logger(), "Collect feedback: distance=%.3f", feedback->distance);
      }
    };

    options.result_callback = [this](const GoalHandleCollect::WrappedResult & result) {
      using ResultCode = rclcpp_action::ResultCode;
      if (result.code == ResultCode::SUCCEEDED) {
        if (result.result) {
          RCLCPP_INFO(this->get_logger(), "Collect succeeded: success=%s", result.result->success ? "true" : "false");
        } else {
          RCLCPP_INFO(this->get_logger(), "Collect succeeded (no result payload)");
        }
      } else if (result.code == ResultCode::ABORTED) {
        RCLCPP_ERROR(this->get_logger(), "Collect aborted by server");
      } else if (result.code == ResultCode::CANCELED) {
        RCLCPP_WARN(this->get_logger(), "Collect was canceled");
      } else {
        RCLCPP_ERROR(this->get_logger(), "Collect finished with unknown result code: %d", static_cast<int>(result.code));
      }
      // keep `collected_` true until the target moves again
    };

    collect_client_->async_send_goal(goal_msg, options);
  }

  void hit_callback(const TargetMsg::SharedPtr msg) {
    if (!msg) return;
    RCLCPP_INFO(this->get_logger(), "Received simulated hit at x=%.3f y=%.3f", msg->x, msg->y);
    // Debounce repeated hits within short time window
    rclcpp::Time now = this->now();
    if (last_hit_time_.nanoseconds() != 0) {
      double since = (now - last_hit_time_).seconds();
      if (since < hit_debounce_time_) {
        RCLCPP_DEBUG(this->get_logger(), "Hit ignored due to debounce (%.3fs < %.3fs)", since, hit_debounce_time_);
        return;
      }
    }
    last_hit_time_ = now;
    // Instead of sending collect immediately, remember pending collect and wait
    // for the tracker to observe the target as static.
    if (!collected_) {
      awaiting_collect_after_hit_ = true;
      pending_collect_x_ = msg->x;
      pending_collect_y_ = msg->y;
      pending_static_start_time_ = rclcpp::Time(0,0,this->get_clock()->get_clock_type());
      RCLCPP_INFO(this->get_logger(), "Pending collect at x=%.3f y=%.3f; waiting for static confirmation", pending_collect_x_, pending_collect_y_);
    } else {
      RCLCPP_DEBUG(this->get_logger(), "Already collected; ignoring hit");
    }
  }

  void collect_started_cb(const TargetMsg::SharedPtr /*msg*/) {
    RCLCPP_INFO(this->get_logger(), "Collect started: pausing tracker outputs");
    paused_ = true;
  }

  void collect_done_cb(const TargetMsg::SharedPtr /*msg*/) {
    RCLCPP_INFO(this->get_logger(), "Collect done: resuming tracker outputs");
    paused_ = false;
    // Reset last observation time to avoid large dt on resume
    last_obs_time_ = this->now();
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