#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

#include "mandua/about.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/sync.h"

#include "sync/kept_devices.h"

namespace mandua::sync {

DeviceList::DeviceList(std::filesystem::path root,
                       std::function<void()> changed)
    : root_(std::move(root)), changed_(std::move(changed)) {
  try {
    if (const auto config = LoadConfig(root_)) {
      state_ = KeptDevices(root_, config->key);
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

void DeviceList::Run(std::function<void(Remote&, VaultKey&)> work) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy) return;
    state_.busy = true;
    state_.error.clear();
    state_.unreachable = false;
  }
  if (worker_.joinable()) worker_.join();
  worker_ = std::thread([this, work = std::move(work)] {
    std::optional<std::vector<Device>> devices;
    std::string error;
    bool unreachable = false;
    bool outdated = false;
    const auto now = std::chrono::system_clock::now();
    try {
      auto config = LoadConfig(root_);
      if (!config) {
        throw std::runtime_error(Tr("Synchronization is not set up"));
      }
      const std::shared_ptr<Remote> remote = Connect(config->server);
      {
        const std::lock_guard lock(mutex_);
        if (leaving_) return;
        remote_ = remote;
      }
      CatchUp(root_, *remote, config->key);
      if (work) work(*remote, config->key);
      devices = ListDevices(root_, *remote, config->key);
      outdated = IsOlderBuild(remote->BuildThere(), BuildStamp());
      if (devices) {
        KeepDevices(root_, config->key, *devices, now);
      } else {
        error =
            Tr("Your always-on device needs an update to tell which devices "
               "use it");
      }
    } catch (const Unreachable&) {
      unreachable = true;
    } catch (const std::exception& failure) {
      error = failure.what();
    }
    {
      const std::lock_guard lock(mutex_);
      remote_.reset();
      state_.busy = false;
      state_.error = std::move(error);
      state_.unreachable = unreachable;
      state_.outdated = outdated;
      if (devices) {
        state_.devices = *std::move(devices);
        state_.known = now;
        state_.current = true;
      }
    }
    if (changed_) changed_();
  });
}

}  // namespace mandua::sync
