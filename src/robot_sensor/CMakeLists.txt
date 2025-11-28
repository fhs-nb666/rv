cmake_minimum_required(VERSION 3.8)
project(robot_sensor)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 2. 自动在build目录下生成compile_commands.json文件
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(robot_interfaces REQUIRED)
find_package(ament_index_cpp REQUIRED)


add_executable(robot_sensor_node src/robot_sensor_node.cpp)

ament_target_dependencies(robot_sensor_node rclcpp 
std_msgs geometry_msgs tf2_ros robot_interfaces)

ament_target_dependencies(robot_sensor_node ament_index_cpp)

install(TARGETS robot_sensor_node
  DESTINATION lib/${PROJECT_NAME})

# install launch and config so `ros2 launch robot_sensor ...` works after install
install(DIRECTORY launch
  DESTINATION share/${PROJECT_NAME}/launch)

install(DIRECTORY config
  DESTINATION share/${PROJECT_NAME}/config)

install(DIRECTORY data
  DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  # the following line skips the linter which checks for copyrights
  # comment the line when a copyright and license is added to all source files
  set(ament_cmake_copyright_FOUND TRUE)
  # the following line skips cpplint (only works in a git repo)
  # comment the line when this package is in a git repo and when
  # a copyright and license is added to all source files
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
