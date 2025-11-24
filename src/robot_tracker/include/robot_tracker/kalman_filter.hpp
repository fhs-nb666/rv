#pragma once
#include <Eigen/Dense>

class KalmanFilter2D {

public:
    KalmanFilter2D(double dt, double process_variance, double measurement_variance);

    void predict();
    void update(const Eigen::Vector2d &z);

    // set the time step and update state transition matrix
    void set_dt(double dt);

    // initialize filter state with first measurement
    void initialize(const Eigen::Vector2d &z);

    double x();
    double y();
    double vx();
    double vy();
    Eigen::Vector4d state();

private:

  double dt_;
  Eigen::Matrix4d A_;
  Eigen::Matrix<double, 2, 4> H_;
  Eigen::Matrix4d Q_;
  Eigen::Matrix2d R_;
  Eigen::Vector4d x_;
  Eigen::Matrix4d P_;


};