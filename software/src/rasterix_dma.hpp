// Checked transport for the pinned RasterIX/Xilinx dma-proxy ABI.
#pragma once
#include "IBusConnector.hpp"
#include <sys/ioctl.h>
#include "driver/dmaproxy/kernel/dma-proxy/files/include/dma-proxy.h"
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <stdexcept>
#include <string>

class ZyboDma final : public rr::IBusConnector {
    struct Channel {
        int fd = -1;
        channel_buffer *buffers = nullptr;
        ~Channel() {
            if (buffers) munmap(buffers, sizeof(channel_buffer) * BUFFER_COUNT);
            if (fd >= 0) close(fd);
        }
        void open(const char *path) {
            fd = ::open(path, O_RDWR | O_CLOEXEC);
            if (fd < 0) throw std::runtime_error(std::string("open ") + path + ": " + strerror(errno));
            void *p = mmap(nullptr, sizeof(channel_buffer) * BUFFER_COUNT,
                           PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (p == MAP_FAILED) throw std::runtime_error(std::string("mmap ") + path + ": " + strerror(errno));
            buffers = static_cast<channel_buffer *>(p);
        }
    } tx, rx;
    Channel *pending = nullptr;
    int pendingIndex = 0;
    bool broken = false;
    void check(unsigned index, unsigned size) {
        if (broken) throw std::runtime_error("DMA transport is faulted; restart after hardware recovery");
        if (index >= BUFFER_COUNT || !size || size > BUFFER_SIZE || size % 4)
            throw std::runtime_error("Invalid DMA buffer index, length, or alignment");
    }
    void start(Channel &c, unsigned index, unsigned size) {
        check(index, size);
        blockUntilTransferIsComplete();
        c.buffers[index].length = size;
        int id = static_cast<int>(index);
        if (ioctl(c.fd, START_XFER, &id) < 0) {
            broken = true;
            throw std::runtime_error("DMA START_XFER failed");
        }
        pending = &c; pendingIndex = id;
    }
public:
    ZyboDma() { tx.open("/dev/dma_proxy_tx"); rx.open("/dev/dma_proxy_rx"); }
    ~ZyboDma() override {
        try { blockUntilTransferIsComplete(); } catch (...) { }
        // Driver must synchronously terminate timed-out DMA before returning.
    }
    void writeData(uint8_t index, uint32_t size, uint32_t offset) override {
        if (offset) throw std::runtime_error("DMA write offset unsupported");
        start(tx, index, size);
    }
    void readData(uint8_t index, uint32_t size) override {
        start(rx, index, size); blockUntilTransferIsComplete();
    }
    void blockUntilTransferIsComplete() override {
        if (!pending) return;
        Channel *c = pending; int id = pendingIndex; pending = nullptr;
        if (ioctl(c->fd, FINISH_XFER, &id) < 0 ||
            c->buffers[id].status != channel_buffer::PROXY_NO_ERROR) {
            broken = true;
            throw std::runtime_error("DMA completion failed or timed out");
        }
    }
    tcb::span<uint8_t> requestWriteBuffer(uint8_t index) override {
        check(index, 4);
        return {reinterpret_cast<uint8_t *>(tx.buffers[index].buffer), BUFFER_SIZE};
    }
    tcb::span<uint8_t> requestReadBuffer(uint8_t index) override {
        check(index, 4);
        return {reinterpret_cast<uint8_t *>(rx.buffers[index].buffer), BUFFER_SIZE};
    }
    uint8_t getWriteBufferCount() const override { return BUFFER_COUNT; }
    uint8_t getReadBufferCount() const override { return BUFFER_COUNT; }
};
