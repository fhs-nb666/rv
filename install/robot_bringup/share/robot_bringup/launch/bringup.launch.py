from launch import LaunchDescription
from launch_ros.actions import Node
from ament_index_python.packages import get_package_share_directory
import os


def generate_launch_description():
    sensor_share = get_package_share_directory('robot_sensor')
    tracker_share = get_package_share_directory('robot_tracker')
    solver_share = get_package_share_directory('robot_solver')
    controller_share = get_package_share_directory('robot_controller')

    return LaunchDescription([
        Node(
            package="robot_sensor",
            executable="robot_sensor_node",
            name="robot_sensor",
            parameters=[
                os.path.join(sensor_share, 'config', 'param.yaml'),
                { 'data_file_path': os.path.join(sensor_share, 'data', 'sensor_data_straight.txt') }
            ],
            output='screen'
        ),
        Node(
            package="robot_tracker",
            executable="tracker_node",
            name="robot_tracker",
                parameters=[os.path.join(tracker_share, 'config', 'param.yaml')],
            output='screen'
        ),
        Node(
            package="robot_solver",
            executable="solver_node",
            name="robot_solver",
                parameters=[os.path.join(solver_share, 'config', 'param.yaml')],
            output='screen'
        ),
        Node(
            package="robot_controller",
            executable="controller_node",
            name="robot_controller",
                parameters=[os.path.join(controller_share, 'config', 'param.yaml')],
            output='screen'
        ),
        # bring up local visualization interactive marker (RViz button)
        Node(
            package='robot_tracker',
            executable='viz_markers.py',
            name='viz_markers',
            output='screen',
            parameters=[{'visualize': True}],
        ),
    ])