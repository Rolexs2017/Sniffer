# Protocol

Device → Host and Host → Device share the same framing.

```
offset  size  field
0       1     magic0 = 0xAA
1       1     magic1 = 0x55
2       1     type
3       1     flags
4       2     length (uint16 LE)
6       N     payload
6+N     1     crc8(type..payload), poly 0x31, init 0
```

## Types (device → host)

| type | name         | payload |
|------|--------------|---------|
| 0x01 | CAN          | id[23:0] BE (3) + dlc (1) + data[0..8]; flags: EXT=1 RTR=2 |
| 0x02 | USART        | raw bytes |
| 0x03 | —            | reserved (бывший SPI) |
| 0x04 | I2C          | addr7 (1) + data; flags: READ=1 NACK=2 |
| 0x05 | RS485        | raw bytes |
| 0x10 | STATUS       | ch(1) + usart_baud u32 + rs485_baud u32 + can_bitrate u32 (LE) |
| 0x11 | LOG          | UTF-8 text |
| 0x20 | SCAN_I2C     | count(1) + addr7[count] |
| 0x21 | SCAN_MODBUS  | count(1) + slave_addr[count] |

## Commands (host → device)

`type = 0x80`, payload: `cmd(1) + args…`

| cmd  | name              | args |
|------|-------------------|------|
| 0x01 | PING              | — |
| 0x02 | SET_CHANNELS      | mask u8 |
| 0x03 | SET_USART_BAUD    | u32 LE |
| 0x04 | SET_RS485_BAUD    | u32 LE |
| 0x05 | SET_CAN_BITRATE   | u32 LE |
| 0x06 | GET_STATUS        | — |
| 0x10 | SCAN_I2C          | start u8, end u8 (default 0x08..0x77) |
| 0x11 | SCAN_MODBUS       | start u8, end u8, timeout_ms u16 LE (default 1..32, 50 ms) |

Channel mask: bit0 CAN, bit1 USART, bit2 reserved, bit3 I2C, bit4 RS485.

### Scanners

- **I2C:** master probe `HAL_I2C_IsDeviceReady` on PB6/PB7 (на время скана EXTI-сниффер отключается).
- **Modbus-RTU:** RS485 USART6, FC 0x03 Read Holding Registers (reg 0, qty 1); ответ или exception = устройство найдено.
