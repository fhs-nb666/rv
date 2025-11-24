#include "robot_tracker/kalman_filter.hpp"

KalmanFilter2D::KalmanFilter2D(double dt, double process_variance, double measurement_variance)
:dt_(dt){

  A_ << 1, 0, dt_, 0,
      0, 1, 0, dt_,
      0, 0, 1, 0,
      0, 0, 0, 1;

    H_ << 1, 0, 0, 0,
          0, 1, 0, 0;

    Q_ = Eigen::Matrix4d::Identity() * process_variance;
    R_ = Eigen::Matrix2d::Identity() * measurement_variance;
    x_ = Eigen::Vector4d::Zero();
    P_ = Eigen::Matrix4d::Identity();
}

void KalmanFilter2D::predict() {
    x_ = A_ * x_;
    P_ = A_ * P_ * A_.transpose() + Q_;
}

void KalmanFilter2D::set_dt(double dt) {
  dt_ = dt;
  A_ << 1, 0, dt_, 0,
      0, 1, 0, dt_,
      0, 0, 1, 0,
      0, 0, 0, 1;
}

void KalmanFilter2D::initialize(const Eigen::Vector2d &z) {
  x_ << z(0), z(1), 0.0, 0.0;
  P_ = Eigen::Matrix4d::Identity();
}

void KalmanFilter2D::update(const Eigen::Vector2d &z) {
  Eigen::Vector2d y = z - H_ * x_;
  Eigen::Matrix2d S = H_ * P_ * H_.transpose() + R_;
  Eigen::Matrix<double, 4, 2> K = P_ * H_.transpose() * S.inverse();
  x_ = x_ + K * y;
  P_ = (Eigen::Matrix4d::Identity() - K * H_) * P_;
}

double KalmanFilter2D::x() { return x_(0); }
double KalmanFilter2D::y() { return x_(1); }
double KalmanFilter2D::vx() { return x_(2); }
double KalmanFilter2D::vy() { return x_(3); }
Eigen::Vector4d KalmanFilter2D::state() { return x_; }
 