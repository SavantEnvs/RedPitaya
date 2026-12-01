// Logic-analyzer protocol decoders (rp-api/api-la/src/decoders): exactly what the public
// rp_la::CLAController::decodeNP(decoder, json_settings, buffer, size) does — build the chosen
// decoder, apply the user's JSON settings, decode the RLE capture, collect the packets.
// (CLAController itself is not linked: its constructor maps the FPGA through /dev/mem.)
//
// Input layout: [decoder selector byte][JSON settings][NUL][RLE capture bytes...]
// Without a NUL the whole remainder is the capture and the settings are empty.
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "decoders/can_decoder.h"
#include "decoders/i2c_decoder.h"
#include "decoders/spi_decoder.h"
#include "decoders/uart_decoder.h"
#include "rp_la.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) return -1;
    std::shared_ptr<Decoder> ptr;
    const uint8_t data_sel = data[0];
    switch (data_sel % 4) {
        case 0: ptr = std::make_shared<can::CANDecoder>(rp_la::LA_DECODER_CAN); break;
        case 1: ptr = std::make_shared<i2c::I2CDecoder>(rp_la::LA_DECODER_I2C); break;
        case 2: ptr = std::make_shared<spi::SPIDecoder>(rp_la::LA_DECODER_SPI); break;
        default: ptr = std::make_shared<uart::UARTDecoder>(rp_la::LA_DECODER_UART); break;
    }
    data++;
    size--;
    std::string json;
    const uint8_t* nul = (const uint8_t*)memchr(data, 0, size);
    if (nul) {
        json.assign((const char*)data, nul - data);
        size -= (nul - data) + 1;
        data = nul + 1;
    }
    // Decoder contract: every <proto>_decoder.cpp decode() FATAL()s (exit(1)) on a null, empty or
    // odd-length buffer — the capture is (count, value) RLE byte pairs, and loadFromFile() rejects
    // such files before decoding. Not a bug, so reject those inputs here.
    if (size == 0 || (size & 1)) return -1;
    // UARTDecoder::setParameters FATAL()s on baudrate 0 (uart_decoder.cpp, "baudrate should not be
    // equal to 0"): check with the library's own settings parser, as setParametersInJSON would.
    if (data_sel % 4 == 3) {
        uart::UARTParameters p;
        if (p.fromJson(json) && p.m_baudrate == 0) return -1;
    }
    std::vector<uint8_t> capture(data, data + size);
    ptr->setParametersInJSON(json);
    (void)ptr->getParametersInJSON();
    ptr->decode(capture.data(), (uint32_t)capture.size());
    (void)ptr->getMemoryUsage();
    auto items = ptr->getSignal();
    volatile uint64_t sink = 0;
    for (auto& itm : items) sink += itm.data + itm.control + itm.line_name.size();
    return 0;
}
