#include "memoryManager.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

constexpr std::size_t MAX_VARIABLE_COUNT = 32;

constexpr const char* BACKING_STORE_HEADER =
    "# CSOPESY backing store: one fixed-length line per swapped-out page (FIFO replacement). FREE = unused slot.\n";

int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}

AccessViolation::AccessViolation(std::uint32_t addr) : std::runtime_error("invalid memory address"), address_(addr) {}

std::uint32_t AccessViolation::address() const noexcept {
  return address_;
}

MemoryManager::MemoryManager(const Config& cfg, std::string backing_store)
    : config(cfg),
      backing_store_(std::move(backing_store)),
      frames_(config.maxOverallMem / config.memPerFrame) {
  //"PID <10> PAGE <5> PROCESS <16> DATA " is 56 characters, then 2 hex digits per byte, then '\n'
  line_len_ = 56 + config.memPerFrame * 2 + 1;
  header_len_ = std::string(BACKING_STORE_HEADER).size();

  open_backing_store();
}

void MemoryManager::allocate(std::uint64_t id, std::string name, std::uint32_t size) {
  //screen -s / screen -c only need [64, 65536] and a power of 2; min/max-mem-per-proc is for scheduler-start
  if ((size & (size - 1)) != 0) {
    throw std::invalid_argument("invalid memory allocation");
  }

  if (processes_.count(id) > 0) {
    throw std::logic_error("process memory already allocated");
  }

  ProcessMemory process;
  process.process_id = id;
  process.process_name = std::move(name);
  process.size = size;

  const std::size_t page_count = (size + config.memPerFrame - 1) / config.memPerFrame;

  process.pages.assign(page_count, {});  //each page's bytes are made on its first page-in
  process.resident.assign(page_count, false);
  process.swapped.assign(page_count, false);
  process.slot.assign(page_count, -1);

  processes_.emplace(id, std::move(process));
}

void MemoryManager::release(std::uint64_t id) {
  auto process = processes_.find(id);

  if (process == processes_.end()) {
    return;
  }

  //its swapped-out pages leave the backing store
  for (long long slot : process->second.slot) {
    if (slot >= 0) {
      free_slot(static_cast<std::size_t>(slot));
    }
  }

  for (std::size_t i = 0; i < frames_.size(); ++i) {
    if (frames_[i].process_id == id) {
      frames_[i].process_id.reset();
      frames_[i].page = 0;

      fifo_.erase(std::remove(fifo_.begin(), fifo_.end(), i), fifo_.end());
    }
  }

  processes_.erase(process);
}

void MemoryManager::touch_symbol_table(std::uint64_t id) {
  ProcessMemory& process = get_process(id);

  ensure_resident(process, 0);
}

std::uint16_t MemoryManager::read(std::uint64_t id, std::uint32_t addr) {
  ProcessMemory& process = get_process(id);

  if (addr > process.size || process.size - addr < sizeof(std::uint16_t)) {
    throw AccessViolation(addr);
  }

  const std::size_t page = addr / config.memPerFrame;
  const std::size_t offset = addr % config.memPerFrame;

  ensure_resident(process, page);

  const std::uint16_t lo = process.pages[page][offset];
  std::uint8_t high_byte{};

  if (offset + 1 < config.memPerFrame) {
    high_byte = process.pages[page][offset + 1];
  } else {
    ensure_resident(process, page + 1);

    high_byte = process.pages[page + 1][0];
  }

  return static_cast<std::uint16_t>(lo | (static_cast<std::uint16_t>(high_byte) << 8));
}

void MemoryManager::write(std::uint64_t id, std::uint32_t addr, std::uint16_t val) {
  ProcessMemory& process = get_process(id);

  if (addr > process.size || process.size - addr < sizeof(std::uint16_t)) {
    throw AccessViolation(addr);
  }

  const std::size_t page = addr / config.memPerFrame;
  const std::size_t offset = addr % config.memPerFrame;

  ensure_resident(process, page);

  process.pages[page][offset] = static_cast<std::uint8_t>(val & 0xff);

  if (offset + 1 < config.memPerFrame) {
    process.pages[page][offset + 1] = static_cast<std::uint8_t>(val >> 8);
  } else {
    ensure_resident(process, page + 1);

    process.pages[page + 1][0] = static_cast<std::uint8_t>(val >> 8);
  }
}

bool MemoryManager::contains(std::uint64_t id) const {
  return (processes_.count(id) > 0);
}

std::uint32_t MemoryManager::allocation_size(std::uint64_t id) const {
  return get_process(id).size;
}

std::size_t MemoryManager::resident_pages(std::uint64_t id) const {
  const auto& process = get_process(id);

  return static_cast<std::size_t>(std::count(process.resident.begin(), process.resident.end(), true));
}

std::size_t MemoryManager::variable_count(std::uint64_t id) const {
  return get_process(id).variable_count;
}

bool MemoryManager::declare_variable(std::uint64_t id) {
  ProcessMemory& process = get_process(id);

  ensure_resident(process, 0);

  if (process.variable_count >= MAX_VARIABLE_COUNT) {
    return false;
  }

  ++process.variable_count;

  return true;
}

void MemoryManager::set_on_core(std::uint64_t id, bool on_core) {
  if (auto entry = processes_.find(id); entry != processes_.end()) {
    entry->second.on_core = on_core;
  }
}

std::size_t MemoryManager::claimable_frames() const {
  std::size_t count = 0;

  for (const Frame& frame : frames_) {
    if (!frame.process_id) {
      ++count;
    } else if (auto owner = processes_.find(*frame.process_id); owner == processes_.end() || !owner->second.on_core) {
      ++count;
    }
  }

  return count;
}

Statistics MemoryManager::statistics() const {
  const auto used_frames = static_cast<std::size_t>(
    std::count_if(frames_.begin(), frames_.end(), [](const Frame& f) { return f.process_id.has_value(); }));

  const std::uint64_t total = config.maxOverallMem;
  const std::uint64_t used = used_frames * config.memPerFrame;

  return {total, used, total - used, paged_in_, paged_out_, used_frames, frames_.size()};
}

std::string MemoryManager::report() const {
  std::ostringstream out;

  const Statistics stats = statistics();

  out << "Memory: " << stats.used << " / " << stats.total << " B used (" << stats.free << " B free)\n"
      << "Frames: " << stats.resident_pages << " / " << stats.total_frames << '\n'
      << "Pages paged in: " << stats.paged_in << '\n'
      << "Pages paged out: " << stats.paged_out << '\n'
      << "Resident pages by process:\n";

  for (const auto& [id, process] : processes_) {
    out << "  " << process.process_name << " (PID " << id << ")  "
        << std::count(process.resident.begin(), process.resident.end(), true) << " / " << process.pages.size() << '\n';
  }

  out << "Backing store: " << backing_store_ << '\n';

  return out.str();
}

void MemoryManager::ensure_resident(ProcessMemory& process, std::size_t page) {
  if (page >= process.pages.size()) {
    throw std::out_of_range("page outside process allocation");
  }

  if (process.resident[page]) {
    return;
  }

  std::size_t frame_idx = frames_.size();

  for (std::size_t i = 0; i < frames_.size(); ++i) {
    if (!frames_[i].process_id) {
      frame_idx = i;

      break;
    }
  }

  //no free frame: FIFO victim, skipping frames of other processes that are on a core
  //(the faulting process may evict its own older pages; the scheduler gives every process on a core
  //at least one frame when it is assigned, so a victim is always found)
  if (frame_idx == frames_.size()) {
    for (auto it = fifo_.begin(); it != fifo_.end(); ++it) {
      const Frame& frame = frames_[*it];

      if (!frame.process_id) {
        continue;
      }

      auto owner = processes_.find(*frame.process_id);

      if (owner == processes_.end() || !owner->second.on_core || owner->first == process.process_id) {
        frame_idx = *it;
        fifo_.erase(it);

        break;
      }
    }

    if (frame_idx == frames_.size()) {
      throw std::runtime_error("no frame available for page-in");
    }

    evict_frame(frame_idx);
  }

  if (process.pages[page].empty()) {
    process.pages[page].assign(config.memPerFrame, 0);  //first touch: an all-zero page
  }

  restore_page(process, page);

  frames_[frame_idx] = Frame{process.process_id, page};

  process.resident[page] = true;

  fifo_.push_back(frame_idx);

  ++paged_in_;
}

void MemoryManager::evict_frame(std::size_t index) {
  Frame& frame = frames_.at(index);

  if (!frame.process_id) {
    return;
  }

  if (auto entry = processes_.find(*frame.process_id); entry != processes_.end()) {
    ProcessMemory& process = entry->second;

    //page-out: write the page into a slot of the backing-store file
    //(process.pages keeps a copy too, used only if the file is deleted or corrupted)
    const std::size_t slot = take_slot();

    process.slot[frame.page] = static_cast<long long>(slot);
    write_slot(slot, &process, frame.page);

    process.resident[frame.page] = false;
    process.swapped[frame.page] = true;

    ++paged_out_;
  }

  frame.process_id.reset();
}

//page-in: read the page back from its slot in the backing-store file, then free the slot
void MemoryManager::restore_page(ProcessMemory& process, std::size_t page) {
  if (!process.swapped[page]) {
    return;  //never swapped out: first touch, the page is still all zeros
  }

  const auto slot = static_cast<std::size_t>(process.slot[page]);
  std::vector<std::uint8_t> bytes;

  if (read_slot(slot, process, page, bytes)) {
    process.pages[page] = std::move(bytes);
  }
  //else: the file was deleted or edited into something unreadable, so keep the copy in process.pages

  free_slot(slot);

  process.slot[page] = -1;
  process.swapped[page] = false;
}

void MemoryManager::flush_backing_store() {
  const auto now = std::chrono::steady_clock::now();

  if (now - last_flush_ < std::chrono::milliseconds(100)) {
    return;
  }

  last_flush_ = now;

  store_.clear();
  store_.flush();  //so anyone opening the file sees the latest slots

  //deleted, truncated or overwritten while running (wrong size or header): recreate it from the copies in memory
  //an edit to slot data that keeps the layout is left alone, and page-in reads the edited bytes
  std::error_code ec;
  const auto size = std::filesystem::file_size(backing_store_, ec);

  std::string header(header_len_, '\0');
  store_.seekg(0);
  store_.read(&header[0], static_cast<std::streamsize>(header_len_));

  if (ec || size != header_len_ + slot_count_ * line_len_ || header != BACKING_STORE_HEADER) {
    open_backing_store();
  }
}

void MemoryManager::open_backing_store() {
  store_.close();
  store_.clear();

  //binary: '\n' stays one byte on Windows, so every line has the same length and slot offsets are exact
  store_.open(backing_store_, std::ios::in | std::ios::out | std::ios::trunc | std::ios::binary);

  store_ << BACKING_STORE_HEADER;

  for (std::size_t slot = 0; slot < slot_count_; ++slot) {
    write_slot(slot, nullptr, 0);
  }

  for (const auto& entry : processes_) {
    const ProcessMemory& process = entry.second;

    for (std::size_t page = 0; page < process.slot.size(); ++page) {
      if (process.slot[page] >= 0) {
        write_slot(static_cast<std::size_t>(process.slot[page]), &process, page);
      }
    }
  }

  store_.flush();
}

std::size_t MemoryManager::take_slot() {
  if (!free_slots_.empty()) {
    const std::size_t slot = free_slots_.back();
    free_slots_.pop_back();
    return slot;
  }

  return slot_count_++;  //no free slot: append a new line at the end of the file
}

void MemoryManager::free_slot(std::size_t slot) {
  write_slot(slot, nullptr, 0);
  free_slots_.push_back(slot);
}

//one slot line: "PID 12         PAGE 3     PROCESS p01              DATA 0a00...\n", always line_len_ long
void MemoryManager::write_slot(std::size_t slot, const ProcessMemory* process, std::size_t page) {
  static const char HEX[] = "0123456789abcdef";

  std::string line;

  if (process) {
    char prefix[64];
    std::snprintf(prefix, sizeof(prefix), "PID %-10llu PAGE %-5llu PROCESS %-16.16s DATA ",
                  static_cast<unsigned long long>(process->process_id), static_cast<unsigned long long>(page),
                  process->process_name.c_str());
    line = prefix;

    for (std::uint8_t byte : process->pages[page]) {
      line += HEX[byte >> 4];
      line += HEX[byte & 0xf];
    }
  } else {
    line = "FREE";
  }

  line.resize(line_len_ - 1, ' ');
  line += '\n';

  store_.clear();
  store_.seekp(static_cast<std::streamoff>(header_len_ + slot * line_len_));
  store_.write(line.data(), static_cast<std::streamsize>(line.size()));
}

bool MemoryManager::read_slot(std::size_t slot, const ProcessMemory& process, std::size_t page,
                              std::vector<std::uint8_t>& out) {
  std::string line(line_len_, '\0');

  store_.clear();
  store_.seekg(static_cast<std::streamoff>(header_len_ + slot * line_len_));
  store_.read(&line[0], static_cast<std::streamsize>(line_len_));

  if (store_.gcount() != static_cast<std::streamsize>(line_len_) || line.compare(0, 4, "PID ") != 0) {
    return false;
  }

  //the slot must still belong to this process and page
  if (std::strtoull(line.c_str() + 4, nullptr, 10) != process.process_id ||
      std::strtoull(line.c_str() + 20, nullptr, 10) != page) {
    return false;
  }

  out.assign(config.memPerFrame, 0);

  for (std::size_t i = 0; i < config.memPerFrame; ++i) {
    const int hi = hex_value(line[56 + i * 2]);
    const int lo = hex_value(line[56 + i * 2 + 1]);

    if (hi < 0 || lo < 0) {
      return false;
    }

    out[i] = static_cast<std::uint8_t>(hi * 16 + lo);
  }

  return true;
}

ProcessMemory& MemoryManager::get_process(std::uint64_t id) {
  auto entry = processes_.find(id);

  if (entry == processes_.end()) {
    throw std::logic_error("process has no memory allocation");
  }

  return entry->second;
}

const ProcessMemory& MemoryManager::get_process(std::uint64_t id) const {
  auto entry = processes_.find(id);

  if (entry == processes_.end()) {
    throw std::logic_error("process has no memory allocation");
  }

  return entry->second;
}

