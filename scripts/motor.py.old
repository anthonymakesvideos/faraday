from time import sleep
import RPi.GPIO as GPIO
import sys
import select
import termios
import tty

DIR = 17 # physical pin 11
STEP = 18 # physical pin 12
EN = 14  # BCM 14
CW = 1
CCW = 0
SPR = 17
delay = 0.001

# Setup GPIO
GPIO.setmode(GPIO.BCM)
GPIO.setup(EN, GPIO.OUT)
GPIO.output(EN, GPIO.LOW)  # Enable the driver
GPIO.setup(DIR, GPIO.OUT)
GPIO.output(DIR, CW)
GPIO.setup(STEP, GPIO.OUT)

def rotate(direction, steps=SPR):
        print("Rotating {'CW' if direction == CW else 'CCW'}")
        GPIO.output(DIR, direction)
        for _ in range(steps):
            GPIO.output(STEP, GPIO.HIGH)
            sleep(delay)
            GPIO.output(STEP, GPIO.LOW)
            sleep(delay)

def setup_terminal():
    old_settings = termios.tcgetattr(sys.stdin)
    tty.setcbreak(sys.stdin.fileno())
    return old_settings

def is_data():
    return select.select([sys.stdin], [], [], 0) == ([sys.stdin], [], [])

try:
    old_settings = setup_terminal()
    print("Press 'q' for CCW, 'p' for CW, 'c' to exit")
    while True:
        if is_data():
            key = sys.stdin.read(1)
            if key == 'q':
                rotate(CCW)
            elif key == 'p':
                rotate(CW)
            elif key == 'c':
                print("Exiting")
                break
        sleep(0.01)  # Prevent CPU overuse

finally:
    termios.tcsetattr(sys.stdin, termios.TCSADRAIN, old_settings)
    GPIO.cleanup()
