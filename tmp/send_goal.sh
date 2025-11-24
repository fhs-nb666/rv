#!/bin/bash
set -e
source /home/fhs/rv/install/local_setup.bash
for i in {1..10}; do
  ros2 action list | grep robot_controller/collect && break || sleep 0.5
done
ros2 action send_goal /robot_controller/collect robot_interfaces/action/Collect "{target: {x: 2.0, y: 0.0, z: 0.0}}"
