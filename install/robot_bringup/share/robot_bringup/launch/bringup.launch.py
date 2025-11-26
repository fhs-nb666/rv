from launch import LaunchDescription
from launch_ros.actions import Node

def generate_launch_description():
    return LaunchDescription([
        Node(
            package="robot_sensor",
            executable="sensor_node",
            name="robot_sensor",
            parameters=["config/sensor.yaml"],
            output='screen'
        ),
        Node(
            package="robot_tracker",
            executable="tracker_node",
            name="robot_tracker",
            parameters=["config/tracker.yaml"],
            output='screen'
        ),
        Node(
            package="robot_solver",
            executable="solver_node",
            name="robot_solver",
            parameters=["config/solver.yaml"],
            output='screen'
        ),
        Node(
            package="robot_controller",
            executable="controller_node",
            name="robot_controller",
            parameters=["config/controller.yaml"],
            output='screen'
        ),
    ])