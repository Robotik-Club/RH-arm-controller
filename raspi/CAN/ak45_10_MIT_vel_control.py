import time
import curses
import can

CAN_CHANNEL = "can0"
MOTOR_ID = 0x02   # your motor CAN ID
SEND_PERIOD = 0.01  # 10 ms

bus = can.interface.Bus(channel=CAN_CHANNEL, interface="socketcan")

def float_to_uint(x, x_min, x_max, bits):
    span = x_max - x_min
    return int((x - x_min) * ((1 << bits) - 1) / span)


def safe_send(msg):
    try:
        bus.send(msg)
        return True
    except can.CanError as e:
        print("CAN send failed:", e)
        return False
    
def send_enable():
    data = [0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFC]
    msg = can.Message(arbitration_id=MOTOR_ID, data=data, is_extended_id=False)
    safe_send(msg)

def send_disable():
    data = [0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFD]
    msg = can.Message(arbitration_id=MOTOR_ID, data=data, is_extended_id=False)
    safe_send(msg)

    
def send_mit_command(p, v, t, kp, kd):
    p_int  = float_to_uint(p,  -12.5,  12.5, 16)
    v_int  = float_to_uint(v,  -30.0,  30.0, 12)
    t_int  = float_to_uint(t,  -18.0,  18.0, 12)
    kp_int = float_to_uint(kp,   0.0, 500.0, 12)
    kd_int = float_to_uint(kd,   0.0,   5.0, 12)

    data = [0] * 8
    data[0] = (p_int >> 8) & 0xFF
    data[1] = p_int & 0xFF
    data[2] = (v_int >> 4) & 0xFF
    data[3] = ((v_int & 0x0F) << 4) | ((kp_int >> 8) & 0x0F)
    data[4] = kp_int & 0xFF
    data[5] = (kd_int >> 4) & 0xFF
    data[6] = ((kd_int & 0x0F) << 4) | ((t_int >> 8) & 0x0F)
    data[7] = t_int & 0xFF

    msg = can.Message(arbitration_id=MOTOR_ID, data=data, is_extended_id=False)
    safe_send(msg)

def main(stdscr):
    curses.curs_set(0)
    stdscr.nodelay(True)
    stdscr.keypad(True)

    velocity = 0.0
    step = 0.1
    p = 0.0
    t = 0.0
    kp = 0.0
    kd = 2.5

    send_enable()
    last_send = 0.0

    try:
        while True:
            ch = stdscr.getch()

            if ch in (ord('+'), ord('=')):
                velocity = min(30.0, velocity + step)
            elif ch in (ord('-'), ord('_')):
                velocity = max(-30.0, velocity - step)
            elif ch == ord('0'):
                velocity = 0.0
            elif ch in (ord('q'), ord('Q')):
                break

            now = time.monotonic()
            if now - last_send >= SEND_PERIOD:
                send_mit_command(p, velocity, t, kp, kd)
                last_send = now

            stdscr.erase()
            stdscr.addstr(0, 0, f"Motor ID: 0x{MOTOR_ID:02X}")
            stdscr.addstr(1, 0, f"Velocity: {velocity:.2f}")
            stdscr.addstr(2, 0, "Keys: + faster | - slower | 0 stop | q quit")
            stdscr.refresh()

            time.sleep(0.001)
    finally:
        try:
            send_disable()
        except can.CanError:
            pass

if __name__ == "__main__":
    curses.wrapper(main)