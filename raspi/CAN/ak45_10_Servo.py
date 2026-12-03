import time
import curses
import can

CAN_CHANNEL = "can0"
MOTOR_ID = 2
CAN_PACKET_SET_POS = 4  # Servo mode Position Mode

bus = can.interface.Bus(channel=CAN_CHANNEL, interface="socketcan")

def send_position_deg(angle_deg: float):
    pos_int = int(angle_deg * 10000.0)
    data = [
        (pos_int >> 24) & 0xFF,
        (pos_int >> 16) & 0xFF,
        (pos_int >> 8) & 0xFF,
        pos_int & 0xFF,
    ]
    msg = can.Message(
        arbitration_id=(CAN_PACKET_SET_POS << 8) | MOTOR_ID,
        is_extended_id=True,
        data=data,
    )
    bus.send(msg)

def main(stdscr):
    curses.curs_set(0)
    stdscr.nodelay(True)

    angle = 0.0
    step = 5.0

    send_position_deg(angle)

    while True:
        key = stdscr.getch()
        if key in (ord('+'), ord('=')):
            angle += step
            send_position_deg(angle)
        elif key in (ord('-'), ord('_')):
            angle -= step
            send_position_deg(angle)
        elif key == ord('0'):
            angle = 0.0
            send_position_deg(angle)
        elif key in (ord('q'), ord('Q')):
            break

        stdscr.erase()
        stdscr.addstr(0, 0, f"Target angle: {angle:.1f} deg")
        stdscr.addstr(2, 0, "+ increase")
        stdscr.addstr(3, 0, "- decrease")
        stdscr.addstr(4, 0, "0 zero")
        stdscr.addstr(5, 0, "q quit")
        stdscr.refresh()
        time.sleep(0.01)

if __name__ == "__main__":
    curses.wrapper(main)