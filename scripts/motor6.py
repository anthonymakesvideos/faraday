from time import sleep
import RPi.GPIO as GPIO
import sys
import tty
import termios

# Pin definitions (BCM)
DIR = 20   # physical pin 38
STEP = 16  # physical pin 36
EN = 21    # physical pin 40

CW = 1
CCW = 0

SPR = 800       # steps per move
delay = 0.002   # more stable timing

# GPIO setup
GPIO.setmode(GPIO.BCM)
GPIO.setup(EN, GPIO.OUT)
GPIO.setup(DIR, GPIO.OUT)
GPIO.setup(STEP, GPIO.OUT)

# Enable driver (ACTIVE LOW)
GPIO.output(EN, GPIO.LOW)
GPIO.output(DIR, CW)

def rotate(direction, steps=SPR):
    print(f"Rotating {'CW' if direction == CW else 'CCW'}")
    GPIO.output(DIR, direction)

    for _ in range(steps):
        GPIO.output(STEP, GPIO.HIGH)
        sleep(delay)
        GPIO.output(STEP, GPIO.LOW)
        sleep(delay)

def getch():
    """Read single character (works over SSH)"""
    fd = sys.stdin.fileno()
    old_settings = termios.tcgetattr(fd)
    try:
        tty.setraw(fd)
        ch = sys.stdin.read(1)
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, old_settings)
    return ch

try:
    print("Press 'p' = CW, 'q' = CCW, 'c' = exit")

    while True:
        key = getch()

        if key == 'p':
            rotate(CW)

        elif key == 'q':
            rotate(CCW)

        elif key == 'c':
            print("Exiting...")
            break

finally:
    GPIO.output(EN, GPIO.HIGH)  # Disable driver
    GPIO.cleanup()
