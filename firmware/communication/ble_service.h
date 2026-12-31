#ifndef BLE_SERVICE_H_
#define BLE_SERVICE_H_

#include <stdint.h>
#include <stdbool.h>

/* Cordio BLE peripheral wrapper (based on the MSDK BLE_periph example).
 * Advertises as "TrustBLE" with a notify characteristic (Arm WP service).
 * Reports are sent as two notifications: payload bytes, then tag bytes -
 * each fits the default 23-byte ATT MTU without negotiation. */

/* Initialize WSF/Cordio stack and start advertising. Call once from main. */
void ble_service_init(void);

/* Run the WSF dispatcher for approximately ms milliseconds (instead of a
 * blocking delay, so BLE events/timers keep processing). */
void ble_service_pump_ms(uint32_t ms);

/* Send one authenticated report (payload, then tag) to a connected central.
 * Returns false when no central is connected/notifications not enabled. */
bool ble_service_send_report(const uint8_t *payload, uint32_t payload_len,
                             const uint8_t *tag, uint32_t tag_len);

#endif /* BLE_SERVICE_H_ */
