from time import sleep, time
import RPi.GPIO as GPIO
import sys
import select
import termios
import tty

# === Configuration ===
DIR_PIN     = 17      # Direction
STEP_PIN    = 18      # Step pulse
EN_PIN      = 14      # Enable (LOW = enabled)
CW          = 1       # Clockwise direction
CCW         = 0       # Counter-clockwise
DELAY       = 0.0008  # Step pulse delay (half-cycle) — tune 0.0005–0.002
STEPS_PER_KEY = 2     # Steps per single keypress (1 = max responsiveness, 3–5 = smoother)
REPEAT_DELAY  = 0.18  # ms before repeat starts when holding key
REPEAT_RATE   = 0.035 # Delay between repeated steps (controls hold speed)

# === GPIO Setup ===
GPIO.setmode(GPIO.BCM)
GPIO.setup(EN_PIN, GPIO.OUT)
GPIO.output(EN_PIN, GPIO.LOW)   # Enable driver
GPIO.setup(DIR_PIN, GPIO.OUT)
GPIO.setup(STEP_PIN, GPIO.OUT)

def step_once(direction):
    """Send one microstep (or full step) in the given direction"""
    GPIO.output(DIR_PIN, direction)
    GPIO.output(STEP_PIN, GPIO.HIGH)
    sleep(DELAY)
    GPIO.output(STEP_PIN, GPIO.LOW)
    sleep(DELAY)

def setup_terminal():
    """Set terminal to cbreak mode for non-blocking single-key reading"""
    old_settings = termios.tcgetattr(sys.stdin)
    tty.setcbreak(sys.stdin.fileno())
    return old_settings

def is_data():
    """Non-blocking check if a key is waiting"""
    return select.select([sys.stdin], [], [], 0) == ([sys.stdin], [], [])

# === Main Program ===
try:
    old_settings = setup_terminal()
    print("Responsive stepper control (DRV8825 / future TMC)")
    print("  'p'       → CW steps")
    print("  'q'       → CCW steps")
    print("  hold key  → continuous motion")
    print("  'c'       → exit cleanly")
    print(f"  Delay: {DELAY*1000:.1f} ms half-cycle | {STEPS_PER_KEY} steps/key")

    last_key = None
    last_key_time = 0

    while True:
        now = time()

        if is_data():
            key = sys.stdin.read(1).lower()  # case insensitive
            if key == 'c':
                print("\nExiting...")
                break
            elif key in ('q', 'p'):
                last_key = key
                last_key_time = now
                # Immediate action on fresh press
                direction = CCW if key == 'q' else CW
                for _ in range(STEPS_PER_KEY):
                    step_once(direction)
                print(f"→ {'CCW' if direction == CCW else 'CW'} ({STEPS_PER_KEY} steps)", end='\r')

        # Handle held key repeat
        elif last_key in ('q', 'p') and (now - last_key_time > REPEAT_DELAY):
            direction = CCW if last_key == 'q' else CW
            step_once(direction)
            sleep(REPEAT_RATE)  # Controls how fast it repeats
            print(f"→ {'CCW' if direction == CCW else 'CW'} (holding)   ", end='\r')

        else:
            sleep(0.001)  # Very light sleep – keeps CPU low but responsive

except KeyboardInterrupt:
    print("\nInterrupted by Ctrl+C")

finally:
    print("Cleaning up...")
    termios.tcsetattr(sys.stdin, termios.TCSADRAIN, old_settings)
    GPIO.output(EN_PIN, GPIO.HIGH)  # Disable driver
    GPIO.cleanup()
    sys.stdout.flush()
