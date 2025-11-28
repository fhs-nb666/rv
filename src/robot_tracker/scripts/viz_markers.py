#!/usr/bin/python3
import math
import rclpy
from rclpy.node import Node
from robot_interfaces.msg import Target
from robot_interfaces.msg import Control
from visualization_msgs.msg import Marker
from visualization_msgs.msg import InteractiveMarker, InteractiveMarkerControl, InteractiveMarkerFeedback
from interactive_markers.interactive_marker_server import InteractiveMarkerServer
from std_msgs.msg import Bool


def yaw_to_quaternion(yaw):
    qz = math.sin(yaw * 0.5)
    qw = math.cos(yaw * 0.5)
    return (0.0, 0.0, qz, qw)


class VizMarkersNode(Node):
    def __init__(self):
        super().__init__('viz_markers')
        self.declare_parameter('visualize', True)
        self.visualize = self.get_parameter('visualize').value

        # publishers
        self.target_pub = self.create_publisher(Marker, '/viz/target_marker', 10)
        self.hit_pub = self.create_publisher(Marker, '/viz/hit_marker', 10)
        self.ctrl_pub = self.create_publisher(Marker, '/viz/control_marker', 10)
        self.text_pub = self.create_publisher(Marker, '/viz/control_text', 10)

        # subscriptions
        self.create_subscription(Target, '/robot_tracker/target', self.cb_target, 10)
        self.create_subscription(Target, '/robot_solver/hit', self.cb_hit, 10)
        self.create_subscription(Control, '/robot_solver/control', self.cb_control, 10)

        # allow dynamic parameter change
        self.add_on_set_parameters_callback(self.param_cb)

        # publisher to control solver firing
        self.enable_pub = self.create_publisher(Bool, '/robot_solver/enable_fire', 10)

        # interactive marker server for RViz button
        self.fire_enabled = False
        try:
            self.ims = InteractiveMarkerServer(self, 'fire_toggle')
            self._create_fire_toggle_marker()
        except Exception as e:
            self.get_logger().warn(f"InteractiveMarkerServer not available: {e}")

    def param_cb(self, params):
        for p in params:
            if p.name == 'visualize' and p.type_ == p.Type.BOOL:
                self.visualize = p.value
        return rclpy.parameter.SetParametersResult(successful=True)

    def cb_target(self, msg: Target):
        if not self.visualize:
            return
        m = Marker()
        m.header = msg.header
        m.ns = 'target'
        m.id = 0
        m.type = Marker.SPHERE
        m.action = Marker.ADD
        m.pose.position.x = msg.x
        m.pose.position.y = msg.y
        m.pose.position.z = 0.0
        m.pose.orientation.w = 1.0
        m.scale.x = 0.2
        m.scale.y = 0.2
        m.scale.z = 0.2
        m.color.r = 0.0
        m.color.g = 0.5
        m.color.b = 1.0
        m.color.a = 0.9
        m.lifetime.sec = 0
        m.lifetime.nanosec = 0
        self.target_pub.publish(m)

    def cb_hit(self, msg: Target):
        if not self.visualize:
            return
        m = Marker()
        m.header = msg.header
        m.ns = 'hit'
        m.id = 0
        m.type = Marker.SPHERE
        m.action = Marker.ADD
        m.pose.position.x = msg.x
        m.pose.position.y = msg.y
        m.pose.position.z = 0.0
        m.pose.orientation.w = 1.0
        m.scale.x = 0.25
        m.scale.y = 0.25
        m.scale.z = 0.25
        m.color.r = 1.0
        m.color.g = 0.2
        m.color.b = 0.2
        m.color.a = 0.9
        m.lifetime.sec = 0
        m.lifetime.nanosec = 0
        self.hit_pub.publish(m)

    def cb_control(self, msg: Control):
        if not self.visualize:
            return
        # publish an arrow indicating the control direction and magnitude
        arrow = Marker()
        arrow.header.stamp = rclpy.time.Time().to_msg()
        arrow.header.frame_id = 'world'
        arrow.ns = 'control'
        arrow.id = 0
        arrow.type = Marker.ARROW
        arrow.action = Marker.ADD
        # place arrow at origin pointing to angle
        angle_rad = math.radians(msg.angle)
        # position at origin
        arrow.pose.position.x = 0.0
        arrow.pose.position.y = 0.0
        arrow.pose.position.z = 0.0
        q = yaw_to_quaternion(angle_rad)
        arrow.pose.orientation.x = q[0]
        arrow.pose.orientation.y = q[1]
        arrow.pose.orientation.z = q[2]
        arrow.pose.orientation.w = q[3]
        # length proportional to distance
        arrow.scale.x = max(0.05, msg.distance)
        arrow.scale.y = 0.05
        arrow.scale.z = 0.05
        arrow.color.r = 0.1
        arrow.color.g = 1.0 if msg.fire else 0.5
        arrow.color.b = 0.1
        arrow.color.a = 0.9
        arrow.lifetime.sec = 0
        arrow.lifetime.nanosec = 0
        self.ctrl_pub.publish(arrow)

        # text marker showing fire status
        text = Marker()
        text.header.stamp = arrow.header.stamp
        text.header.frame_id = 'world'
        text.ns = 'control_text'
        text.id = 1
        text.type = Marker.TEXT_VIEW_FACING
        text.action = Marker.ADD
        text.pose.position.x = 0.0
        text.pose.position.y = 0.0
        text.pose.position.z = 0.6
        text.pose.orientation.w = 1.0
        text.scale.z = 0.15
        text.color.r = 1.0 if msg.fire else 1.0
        text.color.g = 0.0 if msg.fire else 1.0
        text.color.b = 0.0
        text.color.a = 1.0
        text.text = f"angle={msg.angle:.1f}\ndist={msg.distance:.2f}\nfire={msg.fire}"
        text.lifetime.sec = 0
        text.lifetime.nanosec = 0
        self.text_pub.publish(text)

    def _create_fire_toggle_marker(self):
        # create an interactive marker with a clickable button
        int_marker = InteractiveMarker()
        int_marker.header.frame_id = 'world'
        int_marker.name = 'fire_toggle'
        int_marker.description = 'Toggle Fire'
        int_marker.scale = 0.3

        box_marker = Marker()
        box_marker.type = Marker.CUBE
        box_marker.scale.x = 0.2
        box_marker.scale.y = 0.2
        box_marker.scale.z = 0.05
        # color depends on current state
        if self.fire_enabled:
            box_marker.color.r = 0.8
            box_marker.color.g = 0.2
            box_marker.color.b = 0.2
        else:
            box_marker.color.r = 0.2
            box_marker.color.g = 0.2
            box_marker.color.b = 0.8
        box_marker.color.a = 0.9

        control = InteractiveMarkerControl()
        control.always_visible = True
        control.markers.append(box_marker)
        control.interaction_mode = InteractiveMarkerControl.BUTTON

        int_marker.controls.append(control)

        # insert without callback; subscribe to feedback topic instead
        self.ims.insert(int_marker)
        self.ims.applyChanges()
        # subscribe to the interactive marker feedback topic
        self.create_subscription(InteractiveMarkerFeedback, '/fire_toggle/feedback', self._fire_toggle_feedback_cb, 10)

    def _fire_toggle_feedback_cb(self, feedback):
        # Only react to explicit button click events to avoid rapid repeated feedback
        try:
            # event_type for button click is BUTTON_CLICK; ignore other event types
            if not hasattr(feedback, 'event_type'):
                return
            # numeric constant for BUTTON_CLICK is available on the message type
            if feedback.event_type != InteractiveMarkerFeedback.BUTTON_CLICK:
                return

            # toggle on button click
            self.fire_enabled = not self.fire_enabled
            b = Bool()
            b.data = self.fire_enabled
            self.enable_pub.publish(b)
            self.get_logger().info(f'RViz fire toggle feedback: published {b.data} to /robot_solver/enable_fire')
            # update marker color
            try:
                self.ims.erase('fire_toggle')
            except Exception:
                pass
            self._create_fire_toggle_marker()
        except Exception as e:
            self.get_logger().error(f'Failed to handle fire_toggle feedback: {e}')


def main(args=None):
    rclpy.init(args=args)
    node = VizMarkersNode()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    node.destroy_node()
    rclpy.shutdown()


if __name__ == '__main__':
    main()
