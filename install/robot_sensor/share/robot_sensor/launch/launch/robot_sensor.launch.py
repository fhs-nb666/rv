from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node
from ament_index_python.packages import get_package_share_directory
import os


def generate_launch_description():
    pkg_share = get_package_share_directory('robot_sensor')
    param_file = os.path.abspath(os.path.join(pkg_share, 'config', 'param.yaml'))
    default_data = os.path.abspath(os.path.join(pkg_share, 'data', 'sensor_data_straight.txt'))

    use_sim_time = LaunchConfiguration('use_sim_time', default='false')
    data_file_path = LaunchConfiguration('data_file_path', default=default_data)

    declare_use_sim_time = DeclareLaunchArgument(
        'use_sim_time', default_value='false', description='Use simulation clock')

    declare_data_file = DeclareLaunchArgument(
        'data_file_path', default_value=default_data, description='Path to sensor data file')

    # Build parameters list: include param file only if it exists (avoids warning),
    # and always provide an absolute data file path to the node.
    parameters = []
    if os.path.isfile(param_file):
        parameters.append(param_file)
    # Pass absolute path for data_file_path so node can open it reliably
    parameters.append({'use_sim_time': use_sim_time, 'data_file_path': default_data})

    sensor_node = Node(
        package='robot_sensor',
        executable='robot_sensor_node',
        name='robot_sensor_node',
        output='screen',
        parameters=parameters,
    )

    return LaunchDescription([
        declare_use_sim_time,
        declare_data_file,
        sensor_node,
    ])
