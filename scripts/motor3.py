from time import sleep
import RPi.GPIO as GPIO
import sys
import select
import termios
import tty

DIR = 17   # physical 11
STEP = 18  # physical 12
# EN is hard-wired to GND - do NOT control it in code anymore
CW = 1
CCW = 0
delay = 0.005   # 5 ms = 100 steps/s – very reliable

GPIO.setmode(GPIO.BCM)
GPIO.setup(DIR, GPIO.OUT)
GPIO.setup(STEP, GPIO.OUT)

def rotate(direction, steps=200):
    print(f"Rotating {'CW' if direction == CW else 'CCW'} - {steps} steps")
    GPIO.output(DIR, direction)
    for _ in range(steps):
        GPIO.output(STEP, GPIO.HIGH)
        sleep(0.001)     # minimum clean high pulse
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
    print("Press 'q' = CCW, 'p' = CW, 'c' = exit")
    last_move_time = 0
    while True:
        if is_data():
            key = sys.stdin.read(1)
            if key == 'q':
                rotate(CCW)
                last_move_time = time.time()
            elif key == 'p':
                rotate(CW)
                last_move_time = time.time()
            elif key == 'c':
                print("Exiting")
                break

        # Keep driver awake: send tiny dummy pulse every ~0.4 s if idle
        current_time = time.time()
        if current_time - last_move_time > 0.4:
            GPIO.output(STEP, GPIO.HIGH)
            sleep(0.0005)
            GPIO.output(STEP, GPIO.LOW)
            sleep(0.4)
            last_move_time = current_time  # reset timer

        sleep(0.01)  # light loop sleep

finally:
    termios.tcsetattr(sys.stdin, termios.TCSADRAIN, old_settings)
    GPIO.cleanup()
