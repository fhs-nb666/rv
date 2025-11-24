#!/usr/bin/python3
import math
import rclpy
from rclpy.node import Node
from robot_interfaces.msg import Target
from visualization_msgs.msg import Marker
from std_msgs.msg import ColorRGBA


def yaw_to_quaternion(yaw):
    qz = math.sin(yaw * 0.5)
    qw = math.cos(yaw * 0.5)
    return (0.0, 0.0, qz, qw)


class VelocityMarkerNode(Node):
    def __init__(self):
        super().__init__('velocity_marker')
        self.sub = self.create_subscription(Target, '/robot_tracker/target', self.cb_target, 10)
        self.pub = self.create_publisher(Marker, '/robot_tracker/velocity_marker', 10)
        self.txt_pub = self.create_publisher(Marker, '/robot_tracker/velocity_text', 10)
        self.declare_parameter('scale', 0.5)
        self.scale = self.get_parameter('scale').value

    def cb_target(self, msg: Target):
        vx = msg.vx
        vy = msg.vy
        speed = math.hypot(vx, vy)
        yaw = math.atan2(vy, vx) if speed > 1e-6 else 0.0

        # Arrow marker for velocity
        arrow = Marker()
        arrow.header = msg.header
        arrow.ns = 'velocity'
        arrow.id = 0
        arrow.type = Marker.ARROW
        arrow.action = Marker.ADD
        # position at target
        arrow.pose.position.x = msg.x
        arrow.pose.position.y = msg.y
        arrow.pose.position.z = 0.0
        q = yaw_to_quaternion(yaw)
        arrow.pose.orientation.x = q[0]
        arrow.pose.orientation.y = q[1]
        arrow.pose.orientation.z = q[2]
        arrow.pose.orientation.w = q[3]
        # scale.x is arrow length, scale.y/z are thickness
        arrow.scale.x = max(0.05, speed * self.scale)
        arrow.scale.y = 0.05
        arrow.scale.z = 0.05
        arrow.color.r = 0.0
        arrow.color.g = 0.8
        arrow.color.b = 0.2
        arrow.color.a = 0.9
        arrow.lifetime.sec = 0
        arrow.lifetime.nanosec = 0

        # Text marker for numeric vx,vy
        text = Marker()
        text.header = msg.header
        text.ns = 'velocity_text'
        text.id = 1
        text.type = Marker.TEXT_VIEW_FACING
        text.action = Marker.ADD
        text.pose.position.x = msg.x
        text.pose.position.y = msg.y
        text.pose.position.z = 0.3
        text.pose.orientation.w = 1.0
        text.scale.z = 0.2  # height of the text
        text.color.r = 1.0
        text.color.g = 1.0
        text.color.b = 1.0
        text.color.a = 1.0
        text.text = f"vx={vx:.2f} m/s\nvy={vy:.2f} m/s"
        text.lifetime.sec = 0
        text.lifetime.nanosec = 0

        self.pub.publish(arrow)
        self.txt_pub.publish(text)


def main(args=None):
    rclpy.init(args=args)
    node = VelocityMarkerNode()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    node.destroy_node()
    rclpy.shutdown()


if __name__ == '__main__':
    main()
