from machine import UART, Pin
import ujson, time

uart = UART(0, baudrate=9600, tx=Pin(0), rx=Pin(1))

def send(msg, prio):
    data = {"proto":"v1","src":"PICO","msg":msg,"priority":prio}
    uart.write(ujson.dumps(data) + "\n")

while True:
    send("Hello from Pico", 4)
    time.sleep(2)

