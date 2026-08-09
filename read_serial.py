import serial, time
try:
    s = serial.Serial('/dev/cu.usbmodem1101', 115200, timeout=1)
    end = time.time() + 10
    while time.time() < end:
        line = s.readline()
        if line:
            print(line.decode('utf-8', errors='replace'), end='')
except Exception as e:
    print("Error:", e)
