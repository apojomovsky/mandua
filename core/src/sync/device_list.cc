#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

#include "mandua/about.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/sync.h"

#include "sync/home_data.h"
#include "sync/kept_devices.h"

namespace mandua::sync {
namespace {

std::string SharedBy(const std::filesystem::path& root,
                     const DeviceConfig& config) {
  return SharesItself(root) ? std::string() : HostOf(config.server.url);
}

}  // namespace

DeviceList::DeviceList(std::filesystem::path root,
                       std::function<void()> changed)
    : root_(std::move(root)), changed_(std::move(changed)) {
  try {
    if (const auto config = LoadConfig(root_)) {
      state_ = KeptDevices(root_, config->key);
      state_.shared_by = SharedBy(root_, *config);
    }
  } catch (const std::exception&) {
    // Asking for them meets the same, and tells it.
    state_ = {};
  }
  Refresh();
}

DeviceList::~DeviceList() {
  {
    const std::lock_guard lock(mutex_);
    leaving_ = true;
    if (remote_) remote_->Cancel();
  }
  if (worker_.joinable()) worker_.join();
}

DeviceListState DeviceList::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
}

void DeviceList::Refresh() {
  Run({});
}

void DeviceList::Rename(std::string id, std::string name) {
  Run([this, id = std::move(id), name = std::move(name)](Remote& remote,
                                                         const VaultKey& key) {
    RenameDevice(root_, remote, key, id, name);
  });
}

void DeviceList::Remove(std::string id) {
  Run([this, id = std::move(id)](Remote& remote, VaultKey& key) {
    key = RemoveDevice(root_, remote, key, id);
  });
}

void DeviceList::Leave(bool anyway) {
  if (anyway) {
    return Start([this](DeviceListState& next) {
      Disconnect(root_);
      next.left = true;
    });
  }
  Start([this](DeviceListState& next) {
    try {
      const auto config = Connected();
      const auto remote = Reach(config);
      LeaveDevices(root_, *remote, config.key);
      next.left = true;
    } catch (const std::exception&) {
      next.cannot_leave = true;
      throw;
    }
  });
}

DeviceConfig DeviceList::Connected() const {
  auto config = LoadConfig(root_);
  if (!config) throw std::runtime_error(Tr("Synchronization is not set up"));
  return *std::move(config);
}

std::shared_ptr<Remote> DeviceList::Reach(const DeviceConfig& config) {
  std::shared_ptr<Remote> remote = Connect(config.server);
  const std::lock_guard lock(mutex_);
  if (leaving_) remote->Cancel();
  remote_ = remote;
  return remote;
}

void DeviceList::Run(std::function<void(Remote&, VaultKey&)> work) {
  Start([this, work = std::move(work)](DeviceListState& next) {
    auto config = Connected();
    const auto remote = Reach(config);
    CatchUp(root_, *remote, config.key);
    if (work) work(*remote, config.key);
    RemoveWhoLeft(root_, *remote, config.key);
    auto devices = ListDevices(root_, *remote, config.key);
    next.outdated = IsOlderBuild(remote->BuildThere(), BuildStamp());
    if (!devices) {
      throw std::runtime_error(
          Tr("Your always-on device needs an update to tell which devices "
             "use it"));
    }
    const auto now = std::chrono::system_clock::now();
    KeepDevices(root_, config.key, *devices, now);
    next.devices = *std::move(devices);
    next.known = now;
    // It may have been found at another.
    next.shared_by = SharedBy(root_, Connected());
    next.current = true;
  });
}

void DeviceList::Start(std::function<void(DeviceListState&)> work) {
  DeviceListState next;
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy) return;
    state_.busy = true;
    state_.error.clear();
    state_.unreachable = false;
    state_.cannot_leave = false;
    next = state_;
  }
  if (worker_.joinable()) worker_.join();
  worker_ = std::thread([this, work = std::move(work), next]() mutable {
    try {
      work(next);
    } catch (const Unreachable&) {
      next.unreachable = true;
    } catch (const std::exception& failure) {
      next.error = failure.what();
    }
    next.busy = false;
    {
      const std::lock_guard lock(mutex_);
      remote_.reset();
      if (leaving_) return;
      state_ = std::move(next);
    }
    if (changed_) changed_();
  });
}

}  // namespace mandua::sync
