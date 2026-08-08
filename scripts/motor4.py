# tmc2209_uart_pi.py
import time
import sys
import select
import termios
import tty
from PyTmcStepper import TMC2209  # ← main class

# ─────────────────────────────────────
# Hardware config
UART_PORT      = "/dev/serial0"     # or /dev/ttyS0 — check raspi-config
UART_BAUD      = 115200
DRIVER_ADDRESS = 0                  # usually 0 if MS1/MS2 = low/low (Adafruit default)
R_SENSE        = 0.110              # most TMC2209 breakouts / Adafruit = 110 mOhm

DIR_PIN  = 17
STEP_PIN = 18
EN_PIN   = None                     # leave None if hardwired low

CW  = 1
CCW = 0

DELAY    = 0.004          # faster than before — tune later
STEPS_PER_MOVE = 200

# ─────────────────────────────────────
tmc = TMC2209(
    port=UART_PORT,
    baudrate=UART_BAUD,
    address=DRIVER_ADDRESS,
    r_sense=R_SENSE
)

def init_driver():
    if not tmc.begin():
        print("!!! Could not communicate with TMC2209 via UART !!!")
        print("Check wiring, 1k resistor, /dev/serial0 enabled, permissions")
        sys.exit(1)

    print("TMC2209 found → UART working")

    # Basic sensible defaults (you can tune a lot more)
    tmc.setMicrosteps(16)           # or 32, 64, 128...
    tmc.setCurrent(600)             # mA — start modest
    tmc.setSpreadCycle(False)       # StealthChop → quiet
    tmc.setCoolStepEnabled(False)   # optional

    print(f"Microsteps: {tmc.getMicrosteps()}")
    print(f"Current:    {tmc.getCurrent()} mA")
    print(f"IFCNT:      {tmc.getIFCNT()}  ← should increment when talking")

# Your original rotate function — now using STEP/DIR
def rotate(direction, steps=STEPS_PER_MOVE):
    print(f"Rotating {'CW' if direction == CW else 'CCW'} - {steps} steps")
    GPIO.output(DIR, direction)

    for _ in range(steps):
        GPIO.output(STEP, GPIO.HIGH)
        time.sleep(0.0008)          # short high pulse
        GPIO.output(STEP, GPIO.LOW)
        time.sleep(DELAY)

# ─────────────────────────────────────
# Setup
GPIO.setmode(GPIO.BCM)
GPIO.setup(DIR,  GPIO.OUT)
GPIO.setup(STEP, GPIO.OUT)
if EN_PIN is not None:
    GPIO.setup(EN_PIN, GPIO.OUT)
    GPIO.output(EN_PIN, GPIO.LOW)

init_driver()

# ─────────────────────────────────────
# Your original terminal input logic
def setup_terminal():
    old = termios.tcgetattr(sys.stdin)
    tty.setcbreak(sys.stdin.fileno())
    return old

def is_data():
    return select.select([sys.stdin], [], [], 0) == ([sys.stdin], [], [])

try:
    old_settings = setup_terminal()
    print("Press 'p' = CW, 'q' = CCW, 'c' = exit")
    last_move = time.time()

    while True:
        if is_data():
            key = sys.stdin.read(1).lower()
            if key == 'q':
                rotate(CCW)
                last_move = time.time()
            elif key == 'p':
                rotate(CW)
                last_move = time.time()
            elif key == 'c':
                print("Exiting")
                break

        # Optional: tiny keep-alive pulse (can usually be removed with UART)
        if time.time() - last_move > 0.4:
            GPIO.output(STEP, GPIO.HIGH)
            time.sleep(0.0005)
            GPIO.output(STEP, GPIO.LOW)
            time.sleep(0.4)
            last_move = time.time()

        time.sleep(0.01)

finally:
    termios.tcsetattr(sys.stdin, termios.TCSADRAIN, old_settings)
    GPIO.cleanup()
    print("Cleaned up")
