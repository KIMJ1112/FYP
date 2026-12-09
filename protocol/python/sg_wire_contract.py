"""Generated from protocol/wire_contract.json. Do not edit by hand."""

PROTOCOL_VERSION = 1
HEADER_BYTES = 24
CRC_BYTES = 2
MAX_PAYLOAD_BYTES = 224
MAX_PACKET_BYTES = 250
UART_BAUD = 115200
NODES = {'hub': 1, 'bridge': 2, 'entrance': 3, 'console': 4, 'cloud': 5, 'extensions': '16..31'}
MESSAGES = {'HELLO': 1, 'HEARTBEAT': 2, 'SENSOR': 3, 'ENTRANCE_EVENT': 4, 'SNAPSHOT': 5, 'COMMAND': 6, 'COMMAND_RESULT': 7, 'ACK': 8, 'CAPTURE_REQUEST': 9, 'CAPTURE_STATUS': 10, 'CONFIG_SET': 11, 'CONFIG_RESULT': 12, 'SNAPSHOT_REQUEST': 13, 'EVENT': 14}
FLAGS = {'entrance_offline': 1, 'cloud_offline': 2, 'bridge_offline': 4, 'alarm_unacked': 8, 'sensor_fault': 16, 'door_fault': 32, 'arming': 64}
ROLE = {'hub': 1, 'bridge': 2, 'entrance': 3, 'console': 4, 'extension': 5}
DOOR = {'unknown': 0, 'closed': 1, 'open': 2, 'fault': 3}
MODE = {'working': 0, 'away': 1, 'night': 2, 'exhibition': 3}
SEVERITY = {'normal': 0, 'warning': 1, 'alarm': 2, 'fault': 3}
QUALITY = {'valid': 0, 'warmup': 1, 'stale': 2, 'error': 3}
OBSERVED = {'off': 0, 'on': 1, 'unknown': 2}
PHASE = {'off': 0, 'on': 1, 'pending': 2, 'fault': 3, 'locked': 4, 'unknown': 5}
OP = {'set_channel': 1, 'set_mode': 2, 'ack_alarm': 3, 'request_unlock': 4, 'all_off': 5}
RESULT = {'received': 0, 'pending': 1, 'executed': 2, 'rejected': 3, 'failed': 4, 'expired': 5}
REASON = {'none': 0, 'locked': 1, 'stale': 2, 'invalid': 3, 'feedback': 4, 'busy': 5, 'unauthorized': 6, 'sensor_fault': 7, 'overcurrent': 8, 'overtemp': 9, 'link_loss': 10}
CAPTURE_STATUS = {'queued': 0, 'captured': 1, 'uploaded': 2, 'failed': 3, 'expired': 4}
EVENT_CODE = {'door_open': 1, 'pir_motion': 2, 'intrusion_risk': 3, 'door_fault': 4, 'node_offline': 5, 'device_fault': 6, 'environment_warning': 7, 'alarm_ack': 8, 'rule_action': 9, 'node_online': 10}
CAPABILITIES = {'door_dual': 1, 'pir': 2, 'camera': 4, 'console_ui': 8, 'env_sensor': 16, 'relay_control': 32, 'power_feedback': 64}
SENSOR_ID = {'temperature_centi_c': 1, 'humidity_centi_pct': 2, 'mq2_mv': 3, 'device_temp_centi_c': 4}
EVIDENCE_MASK = {'door_open': 1, 'pir_motion': 2, 'door_fault': 4, 'device_current': 8, 'device_temp': 16, 'mq2': 32, 'node_missing': 64}
CONFIG_KEY = {'exit_delay_ms': 1, 'fusion_window_ms': 2, 'fan_max_ma': 3, 'light_max_ma': 4, 'device_max_centi_c': 5, 'fan_min_on_ma': 6, 'light_min_on_ma': 7, 'gas_delta_mv': 8, 'auto_fan_temp_centi_c': 9, 'auto_fan_enabled': 10, 'auto_fan_hysteresis_centi_c': 11, 'rule_cooldown_ms': 12, 'gas_rule_enabled': 13}
PAYLOAD_BYTES = {'HELLO': 8, 'HEARTBEAT': 6, 'SENSOR': 10, 'ENTRANCE_EVENT': 9, 'SNAPSHOT': 73, 'COMMAND': 25, 'COMMAND_RESULT': 24, 'ACK': 0, 'CAPTURE_REQUEST': 16, 'CAPTURE_STATUS': 17, 'CONFIG_SET': 9, 'CONFIG_RESULT': 6, 'SNAPSHOT_REQUEST': 0, 'EVENT': 28}
