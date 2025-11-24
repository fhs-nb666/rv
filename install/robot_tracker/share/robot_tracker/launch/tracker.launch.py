from launch import LaunchDescription
from launch_ros.actions import Node

def generate_launch_description():
    return LaunchDescription([
        Node(
            package='robot_tracker',
            executable='tracker_node',
            name='tracker_node',
            output='screen',
            parameters=['config/tracker.yaml'],
        )
        ,
        Node(
            package='robot_tracker',
            executable='vel_marker.py',
            name='velocity_marker',
            output='screen',
        )
    ])