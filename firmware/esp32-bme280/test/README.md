# Pruebas del firmware

Este directorio queda preparado para pruebas unitarias de PlatformIO.
`test_power_logic` prueba los estados y el porcentaje de la pila en la PC:
`pio test -e native`.

La primera prueba práctica será de integración: ESP32 -> Mosquitto -> mosquitto_sub.
