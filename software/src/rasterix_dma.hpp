// Checked transport for this project's fixed-width, versioned kernel ABI.
#pragma once
#include "IBusConnector.hpp"
#include <sys/ioctl.h>
#include "zybo_rix_dma.h"
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <stdexcept>
#include <string>

class ZyboDma final : public rr::IBusConnector {
    struct Channel {
        int fd = -1;
        uint8_t *buffers = nullptr;
        ~Channel() {
            // Close after unmapping; the driver terminates any outstanding DMA.
            if (buffers) munmap(buffers, ZYBO_DMA_BYTES * ZYBO_DMA_BUFFERS);
            if (fd >= 0) close(fd);
        }
        void open(const char *path) {
            fd = ::open(path, O_RDWR | O_CLOEXEC);
            if (fd < 0) throw std::runtime_error(std::string("open ") + path + ": " + strerror(errno));
            zybo_dma_info info{};
            if (ioctl(fd, ZYBO_DMA_INFO, &info) < 0 || info.abi != ZYBO_DMA_ABI ||
                info.buffers != ZYBO_DMA_BUFFERS || info.bytes != ZYBO_DMA_BYTES)
                throw std::runtime_error("RasterIX DMA kernel ABI mismatch");
            void *p = mmap(nullptr, ZYBO_DMA_BYTES * ZYBO_DMA_BUFFERS,
                           PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (p == MAP_FAILED) throw std::runtime_error(std::string("mmap ") + path + ": " + strerror(errno));
            buffers = static_cast<uint8_t *>(p);
        }
    } tx, rx;
    Channel *pending = nullptr;
    bool broken = false;
    void check(unsigned index, unsigned size) {
        if (broken) throw std::runtime_error("DMA transport is faulted; restart after hardware recovery");
        if (index >= ZYBO_DMA_BUFFERS || !size || size > ZYBO_DMA_BYTES || size % 4)
            throw std::runtime_error("Invalid DMA buffer index, length, or alignment");
    }
    void start(Channel &c, unsigned index, unsigned size) {
        check(index, size);
        blockUntilTransferIsComplete();
        zybo_dma_transfer transfer{index, size};
        if (ioctl(c.fd, ZYBO_DMA_START, &transfer) < 0) {
            broken = true;
            throw std::runtime_error("DMA START_XFER failed");
        }
        pending = &c;
    }
public:
    ZyboDma() { tx.open("/dev/zybo_rix_tx"); rx.open("/dev/zybo_rix_rx"); }
    ~ZyboDma() override {
        try { blockUntilTransferIsComplete(); } catch (...) { }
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
        Channel *c = pending; pending = nullptr;
        if (ioctl(c->fd, ZYBO_DMA_WAIT) < 0) {
            broken = true;
            throw std::runtime_error("DMA completion failed or timed out");
        }
    }
    tcb::span<uint8_t> requestWriteBuffer(uint8_t index) override {
        check(index, 4);
        return {tx.buffers + index * ZYBO_DMA_BYTES, ZYBO_DMA_BYTES};
    }
    tcb::span<uint8_t> requestReadBuffer(uint8_t index) override {
        check(index, 4);
        return {rx.buffers + index * ZYBO_DMA_BYTES, ZYBO_DMA_BYTES};
    }
    uint8_t getWriteBufferCount() const override { return ZYBO_DMA_BUFFERS; }
    uint8_t getReadBufferCount() const override { return ZYBO_DMA_BUFFERS; }
};
