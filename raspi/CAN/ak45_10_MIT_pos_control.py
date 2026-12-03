import time
import math
import curses
import can

CAN_CHANNEL = "can0"
MOTOR_ID = 0x02
SEND_PERIOD = 0.01  # 10 ms

# AK45-10 MIT mode limits from the manual table
P_MIN = -20.0   # rad
P_MAX = 20.0    # rad
V_MIN = -45.5   # rad/s
V_MAX = 45.5    # rad/s
T_MIN = -8.0    # Nm
T_MAX = 8.0     # Nm

bus = can.interface.Bus(channel=CAN_CHANNEL, interface="socketcan")


def clamp(x, xmin, xmax):
    return max(xmin, min(xmax, x))


def float_to_uint(x, x_min, x_max, bits):
    x = clamp(x, x_min, x_max)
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
    p_int = float_to_uint(p, P_MIN, P_MAX, 16)
    v_int = float_to_uint(v, V_MIN, V_MAX, 12)
    t_int = float_to_uint(t, T_MIN, T_MAX, 12)
    kp_int = float_to_uint(kp, 0.0, 500.0, 12)
    kd_int = float_to_uint(kd, 0.0, 5.0, 12)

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


def ask_angle(stdscr, prompt, default_deg):
    curses.echo()
    stdscr.nodelay(False)
    stdscr.addstr(10, 0, prompt)
    stdscr.clrtoeol()
    stdscr.refresh()
    s = stdscr.getstr(10, len(prompt), 32).decode("utf-8").strip()
    stdscr.nodelay(True)
    curses.noecho()

    if not s:
        return default_deg

    try:
        return float(s)
    except ValueError:
        return default_deg


def main(stdscr):
    curses.curs_set(0)
    stdscr.nodelay(True)
    stdscr.keypad(True)

    target_deg = 0.0   # Sollposition
    step_deg   = 5.0   # Änderung bei +/-

    kp = 2.0           # Positionssteifigkeit
    kd = 0.5           # Dämpfung

    v_ff = 0.0         # Feedforward Geschwindigkeit
    t_ff = 0.0         # Feedforward Drehmoment

    send_enable()
    last_send = 0.0

    try:
        while True:
            ch = stdscr.getch()

            if ch in (ord('+'), ord('=')):
                target_deg += step_deg
            elif ch in (ord('-'), ord('_')):
                target_deg -= step_deg
            elif ch == ord('0'):
                target_deg = 0.0
            elif ch in (ord('t'), ord('T')):
                target_deg = ask_angle(stdscr, "Enter target angle in degrees: ", target_deg)
            elif ch in (ord('q'), ord('Q')):
                break

            target_rad = math.radians(target_deg)
            target_rad = clamp(target_rad, P_MIN, P_MAX)

            now = time.monotonic()
            if now - last_send >= SEND_PERIOD:
                send_mit_command(target_rad, v_ff, t_ff, kp, kd)
                last_send = now

            stdscr.erase()
            stdscr.addstr(0, 0, f"Motor ID: 0x{MOTOR_ID:02X}")
            stdscr.addstr(1, 0, f"Target angle: {target_deg:.1f} deg")
            stdscr.addstr(2, 0, f"Target rad:   {target_rad:.3f} rad")
            stdscr.addstr(3, 0, f"kp={kp:.2f}  kd={kd:.2f}")
            stdscr.addstr(5, 0, "+ / -  change angle")
            stdscr.addstr(6, 0, "t      type exact angle")
            stdscr.addstr(7, 0, "0      go to zero")
            stdscr.addstr(8, 0, "q      quit")
            stdscr.refresh()

            time.sleep(0.001)

    finally:
        try:
            send_disable()
        except can.CanError:
            pass


if __name__ == "__main__":
    curses.wrapper(main)