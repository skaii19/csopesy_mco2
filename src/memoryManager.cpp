#include "memoryManager.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <ios>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

constexpr std::size_t MAX_VARIABLE_COUNT = 32;

}

namespace multitasking_os::memory {

AccessViolation::AccessViolation(std::uint32_t addr) : std::runtime_error("invalid memory address"), address_(addr) {}

std::uint32_t AccessViolation::address() const noexcept {
  return address_;
}

MemoryManager::MemoryManager(const config::Config& config, std::string backing_store)
    : config_(config),
      backing_store_(std::move(backing_store)),
      frames_(config.max_overall_mem / config.mem_per_frame) {
  std::ofstream clear(backing_store_, std::ios::trunc);

  clear << "# CSOPESY demand-paging backing store (FIFO)\n";
}

void MemoryManager::allocate(std::uint64_t id, std::string name, std::uint32_t size) {
  if (size < config_.min_mem_per_proc || size > config_.max_mem_per_proc || (size & (size - 1)) != 0) {
    throw std::invalid_argument("invalid memory allocation");
  }

  if (processes_.contains(id)) {
    throw std::logic_error("process memory already allocated");
  }

  ProcessMemory process;
  process.process_id = id;
  process.process_name = std::move(name);
  process.size = size;

  const std::size_t page_count = (size + config_.mem_per_frame - 1) / config_.mem_per_frame;

  process.pages.assign(page_count, std::vector<std::uint8_t>(config_.mem_per_frame, 0));
  process.resident.assign(page_count, false);
  process.swapped.assign(page_count, false);

  processes_.emplace(id, std::move(process));
}

void MemoryManager::release(std::uint64_t id) {
  auto process = processes_.find(id);

  if (process == processes_.end()) {
    return;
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

  const std::size_t page = addr / config_.mem_per_frame;
  const std::size_t offset = addr % config_.mem_per_frame;

  ensure_resident(process, page);

  const std::uint16_t lo = process.pages[page][offset];
  std::uint8_t high_byte{};

  if (offset + 1 < config_.mem_per_frame) {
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

  const std::size_t page = addr / config_.mem_per_frame;
  const std::size_t offset = addr % config_.mem_per_frame;

  ensure_resident(process, page);

  process.pages[page][offset] = static_cast<std::uint8_t>(val & 0xff);

  if (offset + 1 < config_.mem_per_frame) {
    process.pages[page][offset + 1] = static_cast<std::uint8_t>(val >> 8);
  } else {
    ensure_resident(process, page + 1);

    process.pages[page + 1][0] = static_cast<std::uint8_t>(val >> 8);
  }
}

bool MemoryManager::contains(std::uint64_t id) const {
  return processes_.contains(id);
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

  if (process.variable_count > MAX_VARIABLE_COUNT) {
    return false;
  }

  ++process.variable_count;

  return true;
}

Statistics MemoryManager::statistics() const {
  const auto used_frames = static_cast<std::size_t>(
    std::count_if(frames_.begin(), frames_.end(), [](const Frame& f) { return f.process_id.has_value(); }));

  const std::uint64_t total = config_.max_overall_mem;
  const std::uint64_t used = used_frames * config_.mem_per_frame;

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

  if (frame_idx == frames_.size()) {
    while (!fifo_.empty()) {
      const std::size_t candidate = fifo_.front();

      fifo_.pop_front();

      if (frames_[candidate].process_id) {
        frame_idx = candidate;

        break;
      }
    }

    if (frame_idx == frames_.size()) {
      throw std::runtime_error("no frame available for page-in");
    }

    evict_frame(frame_idx);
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

    persist_page(process, frame.page);

    process.resident[frame.page] = false;
    process.swapped[frame.page] = true;

    std::fill(process.pages[frame.page].begin(), process.pages[frame.page].end(), std::uint8_t{0});

    ++paged_out_;
  }

  frame.process_id.reset();
}

void MemoryManager::persist_page(const ProcessMemory& process, std::size_t page) const {
  std::ofstream out(backing_store_, std::ios::app);

  if (!out) {
    return;
  }

  out << "PID " << process.process_id << " PROCESS " << process.process_name << " PAGE " << page << " DATA ";

  for (std::uint8_t byte : process.pages[page]) {
    out << std::hex << std::setw(2) << std::setfill('0') << static_cast<unsigned>(byte);
  }

  out << std::dec << '\n';
}

void MemoryManager::restore_page(ProcessMemory& process, std::size_t page) const {
  if (!process.swapped[page]) {
    return;
  }

  std::ifstream in(backing_store_);

  if (!in) {
    throw std::runtime_error("unable to read backing store");
  }

  std::string line;
  std::string latest_data;

  while (std::getline(in, line)) {
    std::istringstream row(line);

    std::string pid_label, name_label, page_label, data_label, process_name, data;
    std::uint64_t pid{};
    std::size_t page_num{};

    if (row >> pid_label >> pid >> name_label >> process_name >> page_label >> page_num >> data_label >> data) {
      if (pid == process.process_id && page_num == page) {
        latest_data = std::move(data);
      }
    }
  }

  if (latest_data.size() != config_.mem_per_frame * 2) {
    throw std::runtime_error("backing-store page is missing or corrupted");
  }

  for (std::size_t i = 0; i < process.pages[page].size(); ++i) {
    unsigned val{};

    const std::string byte = latest_data.substr(i * 2, 2);
    std::istringstream parser(byte);

    parser >> std::hex >> val;

    if (!parser) {
      throw std::runtime_error("backing-store page is corrupted");
    }

    process.pages[page][i] = static_cast<std::uint8_t>(val);
  }

  process.swapped[page] = false;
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

}  // namespace multitasking_os::memory