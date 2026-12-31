#include "engine/devices.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/strings/utf_string_conversions.h"
#include "base/unguessable_token.h"
#include "content/public/browser/bluetooth_chooser.h"
#include "content/public/browser/bluetooth_delegate.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/device_service.h"
#include "content/public/browser/hid_chooser.h"
#include "content/public/browser/hid_delegate.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/serial_chooser.h"
#include "content/public/browser/serial_delegate.h"
#include "content/public/browser/usb_chooser.h"
#include "content/public/browser/usb_delegate.h"
#include "content/public/browser/web_contents.h"
#include "device/bluetooth/public/cpp/bluetooth_uuid.h"
#include "engine/host.h"
#include "engine/tab.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/device/public/cpp/usb/usb_utils.h"
#include "services/device/public/mojom/device_service.mojom.h"
#include "services/device/public/mojom/hid.mojom.h"
#include "services/device/public/mojom/serial.mojom.h"
#include "services/device/public/mojom/usb_device.mojom.h"
#include "services/device/public/mojom/usb_enumeration_options.mojom.h"
#include "services/device/public/mojom/usb_manager.mojom.h"
#include "services/device/public/mojom/usb_manager_client.mojom.h"
#include "third_party/blink/public/mojom/hid/hid.mojom.h"
#include "url/origin.h"

namespace engine {
namespace {

constexpr uint16_t kSecurityKeys = 0xf1d0;

using Names = std::vector<std::pair<std::string, std::string>>;

template <typename Id>
class Given {
 public:
  void Add(const std::string& profile, const url::Origin& site, const Id& id) {
    all_.emplace(profile, site, id);
  }

  bool Has(content::BrowserContext* profile,
           const url::Origin& site,
           const Id& id) const {
    return all_.contains({profile->UniqueId(), site, id});
  }

  void Drop(content::BrowserContext* profile,
            const url::Origin& site,
            const Id& id) {
    all_.erase({profile->UniqueId(), site, id});
  }

  std::set<url::Origin> Forget(std::string_view host) {
    std::set<url::Origin> sites;
    std::erase_if(all_, [&](const auto& one) {
      const bool same = std::get<1>(one).host() == host;
      if (same) {
        sites.insert(std::get<1>(one));
      }
      return same;
    });
    return sites;
  }

 private:
  std::set<std::tuple<std::string, url::Origin, Id>> all_;
};

class Picker {
 public:
  using List = base::RepeatingCallback<Names()>;
  using Done = base::OnceCallback<void(const std::string& id)>;

  Picker(content::RenderFrameHost* frame,
         std::string kind,
         List list,
         Done done)
      : kind_(std::move(kind)),
        list_(std::move(list)),
        done_(std::move(done)) {
    All().insert(this);
    request_ = Ask(
        Tab::IdOf(content::WebContents::FromRenderFrameHost(frame)),
        EngineAskDevice, frame->GetLastCommittedOrigin().Serialize(), Detail(),
        base::BindOnce(&Picker::Answered, weak_.GetWeakPtr()));
  }

  ~Picker() {
    All().erase(this);
    Forget(request_);
  }

  static void Refresh(std::string_view kind) {
    std::vector<base::WeakPtr<Picker>> all;
    for (Picker* one : All()) {
      if (one->kind_ == kind) {
        all.push_back(one->weak_.GetWeakPtr());
      }
    }
    for (const base::WeakPtr<Picker>& one : all) {
      if (one) {
        one->Show();
      }
    }
  }

  void Show() { Update(request_, Detail()); }

  void Show(std::string state) {
    state_ = std::move(state);
    Show();
  }

 private:
  static std::set<Picker*>& All() {
    static base::NoDestructor<std::set<Picker*>> all;
    return *all;
  }

  std::string Detail() const {
    std::vector<std::string> parts = {kind_, state_};
    for (const auto& [id, name] : list_.Run()) {
      parts.push_back(id);
      parts.push_back(name);
    }
    return Joined(parts);
  }

  void Answered(bool yes, const std::string& text) {
    if (done_) {
      std::move(done_).Run(yes ? text : std::string());
    }
  }

  const std::string kind_;
  std::string state_ = "on";
  const List list_;
  Done done_;
  EngineRequest request_ = 0;
  base::WeakPtrFactory<Picker> weak_{this};
};

template <typename Base>
class Holder : public Base {
 public:
  Holder(content::RenderFrameHost* frame,
         std::string kind,
         Picker::List list,
         Picker::Done done)
      : picker_(frame, std::move(kind), std::move(list), std::move(done)) {}

 private:
  Picker picker_;
};

class Ports : public content::SerialDelegate,
              public device::mojom::SerialPortManagerClient {
 public:
  void Forget(std::string_view host) {
    for (const url::Origin& origin : allowed_.Forget(host)) {
      for (Observer& observer : observers_) {
        observer.OnPermissionRevoked(origin);
      }
    }
  }

 private:
  using Info = device::mojom::SerialPortInfo;

  device::mojom::SerialPortManager* Manager() {
    if (!manager_) {
      content::GetDeviceService().BindSerialPortManager(
          manager_.BindNewPipeAndPassReceiver());
      manager_.set_disconnect_handler(
          base::BindOnce(&Ports::Lost, base::Unretained(this)));
      manager_->SetClient(client_.BindNewPipeAndPassRemote());
      manager_->GetDevices(
          false, base::BindOnce(&Ports::Found, base::Unretained(this)));
    }
    return manager_.get();
  }

  void Lost() {
    manager_.reset();
    client_.reset();
    ports_.clear();
    for (Observer& observer : observers_) {
      observer.OnPortManagerConnectionError();
    }
  }

  void Found(std::vector<device::mojom::SerialPortInfoPtr> ports) {
    for (auto& port : ports) {
      ports_.insert_or_assign(port->token, std::move(port));
    }
    Picker::Refresh("serial");
  }

  void OnPortAdded(device::mojom::SerialPortInfoPtr port) override {
    const Info& info =
        *ports_.insert_or_assign(port->token, port.Clone()).first->second;
    for (Observer& observer : observers_) {
      observer.OnPortAdded(info);
    }
    Picker::Refresh("serial");
  }

  void OnPortRemoved(device::mojom::SerialPortInfoPtr port) override {
    ports_.erase(port->token);
    for (Observer& observer : observers_) {
      observer.OnPortRemoved(*port);
    }
    Picker::Refresh("serial");
  }

  void OnPortConnectedStateChanged(
      device::mojom::SerialPortInfoPtr port) override {
    ports_.insert_or_assign(port->token, port.Clone());
    for (Observer& observer : observers_) {
      observer.OnPortConnectedStateChanged(*port);
    }
  }

  static bool Matches(
      const std::vector<blink::mojom::SerialPortFilterPtr>& filters,
      const std::vector<device::BluetoothUUID>& classes,
      const Info& port) {
    if (port.bluetooth_service_class_id &&
        !std::ranges::contains(classes, *port.bluetooth_service_class_id) &&
        *port.bluetooth_service_class_id !=
            device::BluetoothUUID("1101")) {
      return false;
    }
    return filters.empty() ||
           std::ranges::any_of(filters, [&](const auto& filter) {
             if (filter->bluetooth_service_class_id) {
               return port.bluetooth_service_class_id ==
                      filter->bluetooth_service_class_id;
             }
             return !filter->has_vendor_id ||
                    (port.has_vendor_id &&
                     port.vendor_id == filter->vendor_id &&
                     (!filter->has_product_id ||
                      (port.has_product_id &&
                       port.product_id == filter->product_id)));
           });
  }

  std::unique_ptr<content::SerialChooser> RunChooser(
      content::RenderFrameHost* frame,
      std::vector<blink::mojom::SerialPortFilterPtr> filters,
      std::vector<device::BluetoothUUID> classes,
      content::SerialChooser::Callback callback) override {
    Manager();
    auto list = [](Ports* self,
                   const std::vector<blink::mojom::SerialPortFilterPtr>&
                       filters,
                   const std::vector<device::BluetoothUUID>& classes) {
      Names names;
      for (const auto& [token, port] : self->ports_) {
        if (Matches(filters, classes, *port)) {
          names.emplace_back(token.ToString(),
                             port->display_name.value_or(
                                 port->path.BaseName().AsUTF8Unsafe()));
        }
      }
      return names;
    };
    return std::make_unique<Holder<content::SerialChooser>>(
        frame, "serial",
        base::BindRepeating(list, base::Unretained(this), std::move(filters),
                            std::move(classes)),
        base::BindOnce(&Ports::Chosen, base::Unretained(this),
                       frame->GetBrowserContext()->UniqueId(),
                       frame->GetLastCommittedOrigin(), std::move(callback)));
  }

  void Chosen(const std::string& profile,
              url::Origin origin,
              content::SerialChooser::Callback callback,
              const std::string& id) {
    for (const auto& [token, port] : ports_) {
      if (token.ToString() == id) {
        allowed_.Add(profile, origin, token);
        std::move(callback).Run(port.Clone());
        return;
      }
    }
    std::move(callback).Run(nullptr);
  }

  bool CanRequestPortPermission(content::RenderFrameHost* frame) override {
    return true;
  }

  bool HasPortPermission(content::RenderFrameHost* frame,
                         const Info& port) override {
    return allowed_.Has(frame->GetBrowserContext(),
                        frame->GetLastCommittedOrigin(), port.token);
  }

  void RevokePortPermissionWebInitiated(
      content::RenderFrameHost* frame,
      const base::UnguessableToken& token) override {
    const url::Origin origin = frame->GetLastCommittedOrigin();
    allowed_.Drop(frame->GetBrowserContext(), origin, token);
    for (Observer& observer : observers_) {
      observer.OnPermissionRevoked(origin);
    }
  }

  const Info* GetPortInfo(content::RenderFrameHost* frame,
                          const base::UnguessableToken& token) override {
    auto found = ports_.find(token);
    return found == ports_.end() ? nullptr : found->second.get();
  }

  device::mojom::SerialPortManager* GetPortManager(
      content::RenderFrameHost* frame) override {
    return Manager();
  }

  void AddObserver(content::RenderFrameHost* frame,
                   Observer* observer) override {
    observers_.AddObserver(observer);
  }

  void RemoveObserver(content::RenderFrameHost* frame,
                      Observer* observer) override {
    observers_.RemoveObserver(observer);
  }

  std::map<base::UnguessableToken, device::mojom::SerialPortInfoPtr> ports_;
  Given<base::UnguessableToken> allowed_;
  base::ObserverList<Observer> observers_;
  mojo::Remote<device::mojom::SerialPortManager> manager_;
  mojo::Receiver<device::mojom::SerialPortManagerClient> client_{this};
};

class Hids : public content::HidDelegate,
             public device::mojom::HidManagerClient {
 public:
  void Forget(std::string_view host) {
    for (const url::Origin& origin : allowed_.Forget(host)) {
      for (Observer& observer : observers_) {
        observer.OnPermissionRevoked(origin);
      }
    }
  }

 private:
  using Info = device::mojom::HidDeviceInfo;
  using Filters = std::vector<blink::mojom::HidDeviceFilterPtr>;

  device::mojom::HidManager* Manager() {
    if (!manager_) {
      content::GetDeviceService().BindHidManager(
          manager_.BindNewPipeAndPassReceiver());
      manager_.set_disconnect_handler(
          base::BindOnce(&Hids::Lost, base::Unretained(this)));
      manager_->GetDevicesAndSetClient(
          client_.BindNewEndpointAndPassRemote(),
          base::BindOnce(&Hids::Found, base::Unretained(this)));
    }
    return manager_.get();
  }

  void Lost() {
    manager_.reset();
    client_.reset();
    devices_.clear();
    for (Observer& observer : observers_) {
      observer.OnHidManagerConnectionError();
    }
  }

  void Found(std::vector<device::mojom::HidDeviceInfoPtr> devices) {
    for (auto& device : devices) {
      devices_.insert_or_assign(device->guid, std::move(device));
    }
    Picker::Refresh("hid");
  }

  void DeviceAdded(device::mojom::HidDeviceInfoPtr device) override {
    devices_.insert_or_assign(device->guid, device.Clone());
    for (Observer& observer : observers_) {
      observer.OnDeviceAdded(*device);
    }
    Picker::Refresh("hid");
  }

  void DeviceRemoved(device::mojom::HidDeviceInfoPtr device) override {
    devices_.erase(device->guid);
    for (Observer& observer : observers_) {
      observer.OnDeviceRemoved(*device);
    }
    Picker::Refresh("hid");
  }

  void DeviceChanged(device::mojom::HidDeviceInfoPtr device) override {
    devices_.insert_or_assign(device->guid, device.Clone());
    for (Observer& observer : observers_) {
      observer.OnDeviceChanged(*device);
    }
  }

  static bool IsSecurityKey(const Info& device) {
    return std::ranges::any_of(device.collections, [](const auto& one) {
      return one->usage->usage_page == kSecurityKeys;
    });
  }

  static bool MatchesAny(const Filters& filters, const Info& device) {
    return std::ranges::any_of(filters, [&](const auto& filter) {
      if (filter->device_ids) {
        if (filter->device_ids->is_vendor()
                ? filter->device_ids->get_vendor() != device.vendor_id
                : filter->device_ids->get_vendor_and_product()->vendor !=
                          device.vendor_id ||
                      filter->device_ids->get_vendor_and_product()->product !=
                          device.product_id) {
          return false;
        }
      }
      return !filter->usage ||
             std::ranges::any_of(device.collections, [&](const auto& one) {
               return filter->usage->is_page()
                          ? one->usage->usage_page == filter->usage->get_page()
                          : one->usage->usage_page ==
                                    filter->usage->get_usage_and_page()
                                        ->usage_page &&
                                one->usage->usage ==
                                    filter->usage->get_usage_and_page()->usage;
             });
    });
  }

  static std::string GroupOf(const Info& device) {
    return device.physical_device_id.empty() ? device.guid
                                             : device.physical_device_id;
  }

  std::unique_ptr<content::HidChooser> RunChooser(
      content::RenderFrameHost* frame,
      Filters filters,
      Filters excluded,
      content::HidChooser::Callback callback) override {
    Manager();
    auto list = [](Hids* self, const Filters& filters,
                   const Filters& excluded) {
      std::map<std::string, std::string> names;
      for (const auto& [guid, device] : self->devices_) {
        if (!device->is_excluded_by_blocklist && !IsSecurityKey(*device) &&
            (filters.empty() || MatchesAny(filters, *device)) &&
            !MatchesAny(excluded, *device)) {
          names.emplace(GroupOf(*device), device->product_name);
        }
      }
      return Names(names.begin(), names.end());
    };
    return std::make_unique<Holder<content::HidChooser>>(
        frame, "hid",
        base::BindRepeating(list, base::Unretained(this), std::move(filters),
                            std::move(excluded)),
        base::BindOnce(&Hids::Chosen, base::Unretained(this),
                       frame->GetBrowserContext()->UniqueId(),
                       frame->GetLastCommittedOrigin(), std::move(callback)));
  }

  void Chosen(const std::string& profile,
              url::Origin origin,
              content::HidChooser::Callback callback,
              const std::string& id) {
    std::vector<device::mojom::HidDeviceInfoPtr> chosen;
    for (const auto& [guid, device] : devices_) {
      if (GroupOf(*device) == id && !device->is_excluded_by_blocklist &&
          !IsSecurityKey(*device)) {
        allowed_.Add(profile, origin, guid);
        chosen.push_back(device.Clone());
      }
    }
    std::move(callback).Run(std::move(chosen));
  }

  bool IsHidAllowedForFrame(content::RenderFrameHost* frame) override {
    return true;
  }

  bool CanRequestDevicePermission(content::BrowserContext* context,
                                  const url::Origin& origin) override {
    return true;
  }

  bool HasDevicePermission(content::BrowserContext* context,
                           content::RenderFrameHost* frame,
                           const url::Origin& origin,
                           const Info& device) override {
    return allowed_.Has(context, origin, device.guid);
  }

  void RevokeDevicePermission(content::BrowserContext* context,
                              content::RenderFrameHost* frame,
                              const url::Origin& origin,
                              const Info& device) override {
    allowed_.Drop(context, origin, device.guid);
    for (Observer& observer : observers_) {
      observer.OnPermissionRevoked(origin);
    }
  }

  device::mojom::HidManager* GetHidManager(
      content::BrowserContext* context) override {
    return Manager();
  }

  void AddObserver(content::BrowserContext* context,
                   Observer* observer) override {
    observers_.AddObserver(observer);
  }

  void RemoveObserver(content::BrowserContext* context,
                      Observer* observer) override {
    observers_.RemoveObserver(observer);
  }

  bool IsFidoAllowedForOrigin(content::BrowserContext* context,
                              const url::Origin& origin) override {
    return false;
  }

  bool IsServiceWorkerAllowedForOrigin(const url::Origin& origin) override {
    return false;
  }

  const Info* GetDeviceInfo(content::BrowserContext* context,
                            const std::string& guid) override {
    auto found = devices_.find(guid);
    return found == devices_.end() ? nullptr : found->second.get();
  }

  void IncrementConnectionCount(content::BrowserContext* context,
                                const url::Origin& origin) override {}
  void DecrementConnectionCount(content::BrowserContext* context,
                                const url::Origin& origin) override {}

  std::map<std::string, device::mojom::HidDeviceInfoPtr> devices_;
  Given<std::string> allowed_;
  base::ObserverList<Observer> observers_;
  mojo::Remote<device::mojom::HidManager> manager_;
  mojo::AssociatedReceiver<device::mojom::HidManagerClient> client_{this};
};

bool IsKey(const device::mojom::UsbDeviceInfo& device) {
  static constexpr std::pair<uint16_t, uint16_t> kKeys[] = {
      {0x096e, 0x0850}, {0x096e, 0x0852}, {0x096e, 0x0853}, {0x096e, 0x0854},
      {0x096e, 0x0856}, {0x096e, 0x0858}, {0x096e, 0x085a}, {0x096e, 0x085b},
      {0x096e, 0x0880}, {0x09c3, 0x0023}, {0x10c4, 0x8acf}, {0x18d1, 0x5026},
      {0x1a44, 0x00bb}, {0x1d50, 0x60fc}, {0x1e0d, 0xf1ae}, {0x1e0d, 0xf1d0},
      {0x1ea8, 0xf025}, {0x20a0, 0x4287}, {0x24dc, 0x0101}, {0x2581, 0xf1d0},
      {0x2abe, 0x1002}, {0x2ccf, 0x0880}};
  return device.vendor_id == 0x1050 ||
         std::ranges::contains(
             kKeys, std::pair(device.vendor_id, device.product_id));
}

class Usbs : public content::UsbDelegate,
             public device::mojom::UsbDeviceManagerClient {
 public:
  void Forget(std::string_view host) {
    for (const url::Origin& origin : allowed_.Forget(host)) {
      for (Observer& observer : observers_) {
        observer.OnPermissionRevoked(origin);
      }
    }
  }

 private:
  using Info = device::mojom::UsbDeviceInfo;

  device::mojom::UsbDeviceManager* Manager() {
    if (!manager_) {
      content::GetDeviceService().BindUsbDeviceManager(
          manager_.BindNewPipeAndPassReceiver());
      manager_.set_disconnect_handler(
          base::BindOnce(&Usbs::Lost, base::Unretained(this)));
      manager_->EnumerateDevicesAndSetClient(
          client_.BindNewEndpointAndPassRemote(),
          base::BindOnce(&Usbs::Found, base::Unretained(this)));
    }
    return manager_.get();
  }

  void Lost() {
    manager_.reset();
    client_.reset();
    devices_.clear();
    for (Observer& observer : observers_) {
      observer.OnDeviceManagerConnectionError();
    }
  }

  void Found(std::vector<device::mojom::UsbDeviceInfoPtr> devices) {
    for (auto& device : devices) {
      devices_.insert_or_assign(device->guid, std::move(device));
    }
    Picker::Refresh("usb");
  }

  void OnDeviceAdded(device::mojom::UsbDeviceInfoPtr device) override {
    devices_.insert_or_assign(device->guid, device.Clone());
    for (Observer& observer : observers_) {
      observer.OnDeviceAdded(*device);
    }
    Picker::Refresh("usb");
  }

  void OnDeviceRemoved(device::mojom::UsbDeviceInfoPtr device) override {
    devices_.erase(device->guid);
    for (Observer& observer : observers_) {
      observer.OnDeviceRemoved(*device);
    }
    Picker::Refresh("usb");
  }

  void AdjustProtectedInterfaceClasses(content::BrowserContext* context,
                                       const url::Origin& origin,
                                       content::RenderFrameHost* frame,
                                       std::vector<uint8_t>& classes) override {
  }

  std::unique_ptr<content::UsbChooser> RunChooser(
      content::RenderFrameHost& frame,
      blink::mojom::WebUsbRequestDeviceOptionsPtr options,
      blink::mojom::WebUsbService::GetPermissionCallback callback) override {
    Manager();
    auto list = [](Usbs* self,
                   const blink::mojom::WebUsbRequestDeviceOptionsPtr&
                       options) {
      Names names;
      for (const auto& [guid, device] : self->devices_) {
        if (!IsKey(*device) &&
            device::UsbDeviceFilterMatchesAny(options->filters, *device) &&
            (options->exclusion_filters.empty() ||
             !device::UsbDeviceFilterMatchesAny(options->exclusion_filters,
                                                *device))) {
          names.emplace_back(
              guid, base::UTF16ToUTF8(
                        device->product_name.value_or(std::u16string())));
        }
      }
      return names;
    };
    return std::make_unique<Holder<content::UsbChooser>>(
        &frame, "usb",
        base::BindRepeating(list, base::Unretained(this), std::move(options)),
        base::BindOnce(&Usbs::Chosen, base::Unretained(this),
                       frame.GetBrowserContext()->UniqueId(),
                       frame.GetLastCommittedOrigin(), std::move(callback)));
  }

  void Chosen(const std::string& profile,
              url::Origin origin,
              blink::mojom::WebUsbService::GetPermissionCallback callback,
              const std::string& id) {
    auto found = devices_.find(id);
    if (found == devices_.end() || IsKey(*found->second)) {
      std::move(callback).Run(nullptr);
      return;
    }
    allowed_.Add(profile, origin, id);
    std::move(callback).Run(found->second.Clone());
  }

  bool PageMayUseUsb(content::Page& page) override { return true; }

  bool CanRequestDevicePermission(content::BrowserContext* context,
                                  const url::Origin& origin) override {
    return true;
  }

  void RevokeDevicePermissionWebInitiated(content::BrowserContext* context,
                                          const url::Origin& origin,
                                          const Info& device) override {
    allowed_.Drop(context, origin, device.guid);
    for (Observer& observer : observers_) {
      observer.OnPermissionRevoked(origin);
    }
  }

  const Info* GetDeviceInfo(content::BrowserContext* context,
                            const std::string& guid) override {
    auto found = devices_.find(guid);
    return found == devices_.end() ? nullptr : found->second.get();
  }

  bool HasDevicePermission(content::BrowserContext* context,
                           content::RenderFrameHost* frame,
                           const url::Origin& origin,
                           const Info& device) override {
    return allowed_.Has(context, origin, device.guid);
  }

  void GetDevices(
      content::BrowserContext* context,
      blink::mojom::WebUsbService::GetDevicesCallback callback) override {
    Manager()->GetDevices(nullptr, std::move(callback));
  }

  void GetDevice(content::BrowserContext* context,
                 const std::string& guid,
                 base::span<const uint8_t> blocked,
                 mojo::PendingReceiver<device::mojom::UsbDevice> receiver,
                 mojo::PendingRemote<device::mojom::UsbDeviceClient> client)
      override {
    Manager()->GetDevice(guid,
                         std::vector<uint8_t>(blocked.begin(), blocked.end()),
                         std::move(receiver), std::move(client));
  }

  void AddObserver(content::BrowserContext* context,
                   Observer* observer) override {
    observers_.AddObserver(observer);
  }

  void RemoveObserver(content::BrowserContext* context,
                      Observer* observer) override {
    observers_.RemoveObserver(observer);
  }

  bool IsServiceWorkerAllowedForOrigin(const url::Origin& origin) override {
    return false;
  }

  void IncrementConnectionCount(content::BrowserContext* context,
                                const url::Origin& origin) override {}
  void DecrementConnectionCount(content::BrowserContext* context,
                                const url::Origin& origin) override {}

  std::map<std::string, device::mojom::UsbDeviceInfoPtr> devices_;
  Given<std::string> allowed_;
  base::ObserverList<Observer> observers_;
  mojo::Remote<device::mojom::UsbDeviceManager> manager_;
  mojo::AssociatedReceiver<device::mojom::UsbDeviceManagerClient> client_{
      this};
};

class Nearby : public content::BluetoothChooser {
 public:
  Nearby(content::RenderFrameHost* frame, const EventHandler& tell)
      : tell_(tell),
        picker_(frame, "bluetooth",
                base::BindRepeating(&Nearby::List, base::Unretained(this)),
                base::BindOnce(&Nearby::Chosen, base::Unretained(this))) {}

 private:
  Names List() const { return Names(names_.begin(), names_.end()); }

  void Chosen(const std::string& id) {
    if (names_.contains(id)) {
      tell_.Run(content::BluetoothChooserEvent::SELECTED, id);
    } else {
      tell_.Run(content::BluetoothChooserEvent::CANCELLED, std::string());
    }
  }

  void SetAdapterPresence(AdapterPresence presence) override {
    if (presence != AdapterPresence::POWERED_ON) {
      names_.clear();
    }
    picker_.Show(presence == AdapterPresence::POWERED_ON     ? "on"
                 : presence == AdapterPresence::POWERED_OFF  ? "off"
                 : presence == AdapterPresence::UNAUTHORIZED ? "denied"
                                                             : "missing");
  }

  void AddOrUpdateDevice(const std::string& id,
                         bool rename,
                         const std::u16string& name,
                         bool connected,
                         bool paired,
                         int strength) override {
    std::string& kept = names_[id];
    if (kept.empty() || (rename && kept != base::UTF16ToUTF8(name))) {
      kept = base::UTF16ToUTF8(name);
      picker_.Show();
    }
  }

  std::map<std::string, std::string> names_;
  const EventHandler tell_;
  Picker picker_;
};

class Radio : public content::BluetoothDelegate {
 private:
  std::unique_ptr<content::BluetoothChooser> RunBluetoothChooser(
      content::RenderFrameHost* frame,
      const content::BluetoothChooser::EventHandler& tell) override {
    return std::make_unique<Nearby>(frame, tell);
  }

  bool MayUseBluetooth(content::RenderFrameHost* frame) override {
    return true;
  }

  AllowWebBluetoothResult AllowWebBluetooth(
      content::BrowserContext* context,
      const url::Origin& requester,
      const url::Origin& embedder) override {
    return AllowWebBluetoothResult::kAllow;
  }

  bool IsBluetoothScanningBlocked(content::BrowserContext* context,
                                  const url::Origin& requester,
                                  const url::Origin& embedder) override {
    return true;
  }
};

Hids* AllHids() {
  static base::NoDestructor<Hids> hids;
  return hids.get();
}

Ports* AllPorts() {
  static base::NoDestructor<Ports> ports;
  return ports.get();
}

Usbs* AllUsbs() {
  static base::NoDestructor<Usbs> usbs;
  return usbs.get();
}

}

content::BluetoothDelegate* Bluetooth() {
  static base::NoDestructor<Radio> radio;
  return radio.get();
}

content::HidDelegate* Hid() {
  return AllHids();
}

content::SerialDelegate* Serial() {
  return AllPorts();
}

content::UsbDelegate* Usb() {
  return AllUsbs();
}

void ForgetDevices(std::string_view host) {
  AllHids()->Forget(host);
  AllPorts()->Forget(host);
  AllUsbs()->Forget(host);
}

}
