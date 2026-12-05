#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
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
    std::vector<long long> slot;        //line in the backing-store file holding each swapped-out page, -1 if none
    std::size_t variable_count{};
    bool on_core{};                     //its frames can't be taken by another process's page fault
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

        //the scheduler marks a process on/off a core; a page fault never takes a frame from another process on a core
        void set_on_core(std::uint64_t process_id, bool on_core);

        //frames a process without any frame could get: free ones, or ones held by processes not on a core
        [[nodiscard]] std::size_t claimable_frames() const;

        [[nodiscard]] Statistics statistics() const;

        [[nodiscard]] std::string report() const;

        //called every tick; every 100 ms it pushes buffered writes to csopesy-backing-store.txt,
        //or recreates the file if someone deleted or truncated it
        void flush_backing_store();

    private:
        Config config;

        std::string backing_store_;
        std::vector<Frame> frames_;
        std::deque<std::size_t> fifo_;
        std::unordered_map<std::uint64_t, ProcessMemory> processes_;

        std::uint64_t paged_in_{};
        std::uint64_t paged_out_{};

        //backing store file: a header line, then fixed-length slot lines, one per swapped-out page
        std::fstream store_;                    //kept open for the whole run
        std::size_t header_len_{};              //bytes before slot 0
        std::size_t line_len_{};                //every slot line is exactly this long, so slot n is at header_len_ + n * line_len_
        std::size_t slot_count_{};              //slots in the file, used and free
        std::vector<std::size_t> free_slots_;   //slots that can be reused
        std::chrono::steady_clock::time_point last_flush_{};

        void ensure_resident(ProcessMemory& process, std::size_t page);

        void evict_frame(std::size_t frame_index);

        void open_backing_store();                                              //(re)creates the file with every used slot
        std::size_t take_slot();
        void free_slot(std::size_t slot);
        void write_slot(std::size_t slot, const ProcessMemory* process, std::size_t page);  //nullptr = mark free
        bool read_slot(std::size_t slot, const ProcessMemory& process, std::size_t page,
                       std::vector<std::uint8_t>& out);                                   //false if missing or corrupt

        void restore_page(ProcessMemory& process, std::size_t page);

        [[nodiscard]] ProcessMemory& get_process(std::uint64_t process_id);

        [[nodiscard]] const ProcessMemory& get_process(std::uint64_t process_id) const;
    };
