#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include "config.h"
#include <vector>

struct ProcessMemory {
    std::uint64_t process_id{};
    std::string process_name;

    std::uint32_t size{};
    std::vector<std::vector<std::uint8_t>> pages;
    std::vector<bool> resident;
    std::vector<bool> swapped;
    std::size_t variable_count{};
};

struct Frame {
    std::optional<std::uint64_t> process_id;
    std::size_t page{};
};

struct Statistics {
    std::uint64_t total{};
    std::uint64_t used{};
    std::uint64_t free{};
    std::uint64_t paged_in{};
    std::uint64_t paged_out{};
    std::size_t resident_pages{};
    std::size_t total_frames{};
};

class AccessViolation : public std::runtime_error {
    public:
        explicit AccessViolation(std::uint32_t address);

        [[nodiscard]] std::uint32_t address() const noexcept;

        private:
        std::uint32_t address_;
};

class MemoryManager {
    public:
        explicit MemoryManager(const Config& config, std::string backing_store = "csopesy-backing-store.txt");

        void allocate(std::uint64_t process_id, std::string process_name, std::uint32_t size);

        void release(std::uint64_t process_id);

        void touch_symbol_table(std::uint64_t process_id);

        [[nodiscard]] std::uint16_t read(std::uint64_t process_id, std::uint32_t address);

        void write(std::uint64_t process_id, std::uint32_t address, std::uint16_t value);

        [[nodiscard]] bool contains(std::uint64_t process_id) const;

        [[nodiscard]] std::uint32_t allocation_size(std::uint64_t process_id) const;

        [[nodiscard]] std::size_t resident_pages(std::uint64_t process_id) const;

        [[nodiscard]] std::size_t variable_count(std::uint64_t process_id) const;

        bool declare_variable(std::uint64_t process_id);

        [[nodiscard]] Statistics statistics() const;

        [[nodiscard]] std::string report() const;

    private:
        Config config;

        std::string backing_store_;
        std::vector<Frame> frames_;
        std::deque<std::size_t> fifo_;
        std::unordered_map<std::uint64_t, ProcessMemory> processes_;

        std::uint64_t paged_in_{};
        std::uint64_t paged_out_{};

        void ensure_resident(ProcessMemory& process, std::size_t page);

        void evict_frame(std::size_t frame_index);

        void persist_page(const ProcessMemory& process_mem, std::size_t page) const;

        void restore_page(ProcessMemory& process, std::size_t page) const;

        [[nodiscard]] ProcessMemory& get_process(std::uint64_t process_id);

        [[nodiscard]] const ProcessMemory& get_process(std::uint64_t process_id) const;
    };
