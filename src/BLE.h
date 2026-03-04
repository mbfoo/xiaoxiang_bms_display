#ifndef BLE_H_
#define BLE_H_

#include <Arduino.h>
#include <BLEDevice.h>

// External BLE scanner and client objects
extern BLEScan* pBLEScan;
extern BLEClient* pClient;
extern BLEAdvertisedDevice* pRemoteDevice;
extern BLERemoteService* pRemoteService;
extern BLERemoteCharacteristic* pRemoteCharacteristic_rx;
extern BLERemoteCharacteristic* pRemoteCharacteristic_tx;

// State flags
extern boolean doScan;
extern boolean doConnect;
extern boolean ble_client_connected;
extern unsigned int ble_packets_requested;
extern unsigned int ble_packets_received;

// Function declarations
void handleBLE();
void bleGatherPackets();
void bleStart();
void blePause();
void bleContinue();
bool connectToServer();
bool sendCommand(uint8_t *data, uint32_t dataLen);
bool bleCollectPacket(char *data, uint32_t dataSize);
bool bmsRequestBasicInfo();
bool bmsRequestCellInfo();
void blePeriodicPoll();  // New function for periodic polling

#endif /* BLE_H_ */
