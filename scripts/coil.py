import RPi.GPIO as GPIO
import time
import sys
import select

# Configuration
HALL_PIN = 17  # BCM GPIO 17 (physical pin 11) - change if using different pin
BOUNCE_TIME = 10  # ms debounce to ignore noise/bounce (adjust if needed, 5-20ms typical)

# Global counter
turn_count = 0

def turn_callback(channel):
        global turn_count
        turn_count += 1

# Setup GPIO
GPIO.setmode(GPIO.BCM)
GPIO.setup(HALL_PIN, GPIO.IN, pull_up_down=GPIO.PUD_UP)  # Internal pull-up

# Add edge detection (use FALLING for active-low sensors common with open-collector)
# Change to GPIO.RISING if your sensor pulls high on magnet detect
GPIO.add_event_detect(HALL_PIN, GPIO.FALLING, callback=turn_callback, bouncetime=BOUNCE_TIME)

print("Coil turn counter started. Spindle turns will be counted.")
print("Press 'r' to reset count, Ctrl+C to quit.")

try:
    while True:
        print("\rCurrent turns: {turn_count}", end="", flush=True)
        time.sleep(0.2)  # Update display ~5 times/sec
                                                
        # Check for reset input
        if sys.stdin in select.select([sys.stdin], [], [], 0)[0]:
            line = sys.stdin.readline().strip().lower()
            if line == 'r':
                turn_count = 0
                print("\nCount reset!")

except KeyboardInterrupt:
    print("\nQuitting... Final turns:", turn_count)

finally:
    GPIO.cleanup()
    print("GPIO cleaned up.")
