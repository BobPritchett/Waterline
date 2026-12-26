"""Show only sanitized device health. An optional rejoin affects the knob alone."""
import sys
import time
import serial
from serial.tools import list_ports


def main():
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != '--rejoin'):
        sys.exit('Usage: python firmware/tools/status.py COMx [--rejoin]')
    name = sys.argv[1]
    device, = [p for p in list_ports.comports() if p.device == name]
    if (device.vid, device.pid) != (0x303A, 0x1001):
        sys.exit('Unexpected device')
    link = serial.Serial(None, 115200, timeout=.4, write_timeout=2)
    link.dtr, link.rts, link.port = True, False, name
    with link as port:
        def control_summary():
            # New builds send a second status line. Older builds only have
            # the first one. Never print arbitrary serial input.
            extra = port.readline().strip()
            if extra.startswith(b'WL ctrl='):
                print(extra.decode('ascii', errors='replace'), flush=True)
                display = port.readline().strip()
                if display.startswith(b'WL screen='):
                    print(display.decode('ascii', errors='replace'), flush=True)

        port.reset_input_buffer()
        try:
            port.write(b'STATUS\n')
        except serial.SerialTimeoutException:
            # A reset can leave the host's USB transmit side stalled.
            # The running knob also reports health every five seconds.
            print('USB request timed out. Listening for the automatic status report.', file=sys.stderr)
        rejoin = len(sys.argv) == 3
        end = time.monotonic() + (45 if rejoin else 8)
        while time.monotonic() < end:
            line = port.readline().strip()
            if not line.startswith((b'WL WL-', b'WL CHECK ')):
                continue
            print(line.decode('ascii', errors='replace'), flush=True)
            if not rejoin:
                if line.startswith(b'WL WL-'):
                    control_summary()
                return
            if line.startswith(b'WL WL-'):
                try:
                    port.write(b'REJOIN\n')
                except serial.SerialTimeoutException:
                    sys.exit('Wi-Fi rejoin unconfirmed. Check the knob before retrying.')
                rejoin = False
                # Keep sampling until both roles are freshly verified again.
                start = time.monotonic()
                while time.monotonic() < end:
                    line = port.readline().strip()
                    if line.startswith(b'WL WL-'):
                        print(line.decode('ascii', errors='replace'), flush=True)
                        if time.monotonic() - start >= 5 and b'panels=0,0 ' in line:
                            control_summary()
                            return
                break
        sys.exit('Timed out waiting for Waterline.')


if __name__ == '__main__':
    main()
