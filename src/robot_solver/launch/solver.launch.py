from launch import LaunchDescription
from launch_ros.actions import Node

def generate_launch_description():
    return LaunchDescription([
        Node(
            package='robot_solver',
            executable='solver_node',
            name='solver_node',
            parameters=['config/param.yaml']
        )
    ])