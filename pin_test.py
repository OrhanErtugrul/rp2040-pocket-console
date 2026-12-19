# GPIO / button wiring test for RP2040-Zero.
# Prints the list of pins currently pulled to GND. With nothing pressed it should print [].
from machine import Pin
import time

gp = [n for n in list(range(16)) + [26, 27, 28, 29] if n not in (4, 5)]  # 4/5 = I2C
pins = {n: Pin(n, Pin.IN, Pin.PULL_UP) for n in gp}
print("Press buttons one at a time...")
last = None
while True:
    low = [n for n, p in pins.items() if p.value() == 0]
    if low != last:
        print("Pins pulled to GND:", low)
        last = low
    time.sleep(0.05)
