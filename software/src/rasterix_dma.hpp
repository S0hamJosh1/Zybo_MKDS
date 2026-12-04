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
#include <cstdlib>
#include <time.h>
#include <array>
#include <vector>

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
    bool profiling = std::getenv("MKDS_PROFILE") != nullptr;
    // Retained as an opt-in transport experiment; board measurements did not
    // justify its additional copy in the default rendering path.
    const bool staged = std::getenv("MKDS_STAGED_DMA") != nullptr;
    unsigned commandBytes = ZYBO_DMA_BYTES;
    std::array<std::vector<uint8_t>, ZYBO_DMA_BUFFERS> writeBuffers;
    static uint64_t nowNs() {
        timespec ts{}; clock_gettime(CLOCK_MONOTONIC, &ts);
        return uint64_t(ts.tv_sec) * 1000000000ull + ts.tv_nsec;
    }
    void check(unsigned index, unsigned size) {
        if (broken) throw std::runtime_error("DMA transport is faulted; restart after hardware recovery");
        if (index >= ZYBO_DMA_BUFFERS || !size || size > ZYBO_DMA_BYTES || size % 4)
            throw std::runtime_error("Invalid DMA buffer index, length, or alignment");
    }
    void start(Channel &c, unsigned index, unsigned size) {
        check(index, size);
        blockUntilTransferIsComplete();
        zybo_dma_transfer transfer{index, size};
        const uint64_t begin = profiling ? nowNs() : 0;
        if (ioctl(c.fd, ZYBO_DMA_START, &transfer) < 0) {
            broken = true;
            throw std::runtime_error("DMA START_XFER failed");
        }
        pending = &c;
        if (profiling) {
            stats.ioctl_ns += nowNs() - begin; ++stats.transfers;
            if (&c == &tx) stats.tx_bytes += size; else stats.rx_bytes += size;
        }
    }
public:
    struct Stats { uint64_t ioctl_ns = 0, copy_ns = 0, tx_bytes = 0, rx_bytes = 0, transfers = 0; } stats;
    ZyboDma() {
        // The first two buffers hold double-buffered command lists; the last
        // is reserved for texture uploads. Smaller lists let the FPGA consume
        // earlier geometry while the CPU constructs the next chunk.
        if (const char *value = std::getenv("MKDS_COMMAND_KB")) {
            char *end = nullptr;
            unsigned long kb = std::strtoul(value, &end, 10);
            if (!*value || *end || kb < 4 || kb > ZYBO_DMA_BYTES / 1024)
                throw std::runtime_error("MKDS_COMMAND_KB must be 4..1024");
            commandBytes = static_cast<unsigned>(kb * 1024);
        }
        tx.open("/dev/zybo_rix_tx"); rx.open("/dev/zybo_rix_rx");
        if (staged) for (auto &buffer : writeBuffers) buffer.resize(ZYBO_DMA_BYTES);
    }
    ~ZyboDma() override {
        try { blockUntilTransferIsComplete(); } catch (...) { }
    }
    void writeData(uint8_t index, uint32_t size, uint32_t offset) override {
        if (offset) throw std::runtime_error("DMA write offset unsupported");
        check(index, size);
        if (staged) {
            // CPU command construction uses cached RAM. Wait before replacing
            // the coherent DMA buffer, then copy the finished batch exactly once.
            blockUntilTransferIsComplete();
            const uint64_t begin = profiling ? nowNs() : 0;
            std::memcpy(tx.buffers + index * ZYBO_DMA_BYTES, writeBuffers[index].data(), size);
            if (profiling) stats.copy_ns += nowNs() - begin;
        }
        start(tx, index, size);
    }
    void readData(uint8_t index, uint32_t size) override {
        start(rx, index, size); blockUntilTransferIsComplete();
    }
    void blockUntilTransferIsComplete() override {
        if (!pending) return;
        Channel *c = pending; pending = nullptr;
        const uint64_t begin = profiling ? nowNs() : 0;
        if (ioctl(c->fd, ZYBO_DMA_WAIT) < 0) {
            broken = true;
            throw std::runtime_error("DMA completion failed or timed out");
        }
        if (profiling) stats.ioctl_ns += nowNs() - begin;
    }
    tcb::span<uint8_t> requestWriteBuffer(uint8_t index) override {
        check(index, 4);
        return {staged ? writeBuffers[index].data() : tx.buffers + index * ZYBO_DMA_BYTES,
                index + 1 < ZYBO_DMA_BUFFERS ? commandBytes : ZYBO_DMA_BYTES};
    }
    tcb::span<uint8_t> requestReadBuffer(uint8_t index) override {
        check(index, 4);
        return {rx.buffers + index * ZYBO_DMA_BYTES, ZYBO_DMA_BYTES};
    }
    uint8_t getWriteBufferCount() const override { return ZYBO_DMA_BUFFERS; }
    uint8_t getReadBufferCount() const override { return ZYBO_DMA_BUFFERS; }
};
