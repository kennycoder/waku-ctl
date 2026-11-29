#include "tray.hpp"

#ifdef WAKU_HAS_GIO
#include "../tray_icon_data.hpp"
#include <gio/gio.h>
#include <stb_image.h>
#include <cstdint>
#include <string>
#include <vector>

namespace waku {
namespace {

const char* kSniIntrospectionXml = R"XML(
<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconPixmap" type="a(iiay)" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <property name="Menu" type="o" access="read"/>
    <method name="Activate">
      <arg name="x" type="i" direction="in"/>
      <arg name="y" type="i" direction="in"/>
    </method>
    <method name="SecondaryActivate">
      <arg name="x" type="i" direction="in"/>
      <arg name="y" type="i" direction="in"/>
    </method>
  </interface>
</node>
)XML";

const char* kDbusMenuIntrospectionXml = R"XML(
<node>
  <interface name="com.canonical.dbusmenu">
    <property name="Version" type="u" access="read"/>
    <property name="Status" type="s" access="read"/>
    <method name="GetLayout">
      <arg name="parentId" type="i" direction="in"/>
      <arg name="recursionDepth" type="i" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="revision" type="u" direction="out"/>
      <arg name="layout" type="(ia{sv}av)" direction="out"/>
    </method>
    <method name="GetGroupProperties">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="properties" type="a(ia{sv})" direction="out"/>
    </method>
    <method name="Event">
      <arg name="id" type="i" direction="in"/>
      <arg name="eventId" type="s" direction="in"/>
      <arg name="data" type="v" direction="in"/>
      <arg name="timestamp" type="u" direction="in"/>
    </method>
    <method name="AboutToShow">
      <arg name="id" type="i" direction="in"/>
      <arg name="needUpdate" type="b" direction="out"/>
    </method>
  </interface>
</node>
)XML";

GVariant* buildMenuItemProps(const char* label) {
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&b, "{sv}", "label", g_variant_new_string(label));
    g_variant_builder_add(&b, "{sv}", "enabled", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&b, "{sv}", "visible", g_variant_new_boolean(TRUE));
    return g_variant_builder_end(&b);
}

GVariant* buildEmptyChildren() {
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("av"));
    return g_variant_builder_end(&b);
}

class LinuxGioTray final : public SystemTray {
public:
    ~LinuxGioTray() override { shutdown(); }

    bool init(std::function<void()> onOpen, std::function<void()> onQuit) override {
        onOpen_ = std::move(onOpen);
        onQuit_ = std::move(onQuit);

        loadIconArgb();

        GError* err = nullptr;
        bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
        if (!bus_) {
            if (err) g_error_free(err);
            return false;
        }

        sniIntrospection_ = g_dbus_node_info_new_for_xml(kSniIntrospectionXml, nullptr);
        menuIntrospection_ = g_dbus_node_info_new_for_xml(kDbusMenuIntrospectionXml, nullptr);
        if (!sniIntrospection_ || !menuIntrospection_) return false;

        static const GDBusInterfaceVTable sniVtable = {
            &LinuxGioTray::onSniMethodCall,
            &LinuxGioTray::onSniGetProperty,
            nullptr,
            {nullptr}
        };
        static const GDBusInterfaceVTable menuVtable = {
            &LinuxGioTray::onMenuMethodCall,
            &LinuxGioTray::onMenuGetProperty,
            nullptr,
            {nullptr}
        };

        sniRegId_ = g_dbus_connection_register_object(
            bus_, "/StatusNotifierItem", sniIntrospection_->interfaces[0],
            &sniVtable, this, nullptr, nullptr);
        menuRegId_ = g_dbus_connection_register_object(
            bus_, "/MenuBar", menuIntrospection_->interfaces[0],
            &menuVtable, this, nullptr, nullptr);
        if (sniRegId_ == 0 || menuRegId_ == 0) return false;

        std::string busName = "org.kde.StatusNotifierItem-" + std::to_string(getpid()) + "-1";
        ownerId_ = g_bus_own_name_on_connection(
            bus_, busName.c_str(), G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);

        g_dbus_connection_call(
            bus_,
            "org.kde.StatusNotifierWatcher",
            "/StatusNotifierWatcher",
            "org.kde.StatusNotifierWatcher",
            "RegisterStatusNotifierItem",
            g_variant_new("(s)", busName.c_str()),
            nullptr,
            G_DBUS_CALL_FLAGS_NONE,
            -1,
            nullptr,
            nullptr,
            nullptr);

        return true;
    }

    void pollEvents() override {
        while (g_main_context_pending(nullptr)) {
            g_main_context_iteration(nullptr, FALSE);
        }
    }

    void shutdown() override {
        if (ownerId_ != 0) {
            g_bus_unown_name(ownerId_);
            ownerId_ = 0;
        }
        if (bus_) {
            if (sniRegId_ != 0) {
                g_dbus_connection_unregister_object(bus_, sniRegId_);
                sniRegId_ = 0;
            }
            if (menuRegId_ != 0) {
                g_dbus_connection_unregister_object(bus_, menuRegId_);
                menuRegId_ = 0;
            }
        }
        if (sniIntrospection_) {
            g_dbus_node_info_unref(sniIntrospection_);
            sniIntrospection_ = nullptr;
        }
        if (menuIntrospection_) {
            g_dbus_node_info_unref(menuIntrospection_);
            menuIntrospection_ = nullptr;
        }
        if (bus_) {
            g_object_unref(bus_);
            bus_ = nullptr;
        }
    }

private:
    void loadIconArgb() {
        int w = 0, h = 0, ch = 0;
        unsigned char* rgba = stbi_load_from_memory(kTrayPngData, static_cast<int>(kTrayPngSize), &w, &h, &ch, 4);
        if (!rgba || w <= 0 || h <= 0) {
            if (rgba) stbi_image_free(rgba);
            return;
        }
        iconW_ = w;
        iconH_ = h;
        iconArgb_.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
        for (std::size_t i = 0; i < static_cast<std::size_t>(w) * static_cast<std::size_t>(h); ++i) {
            iconArgb_[i * 4 + 0] = rgba[i * 4 + 3]; // A
            iconArgb_[i * 4 + 1] = rgba[i * 4 + 0]; // R
            iconArgb_[i * 4 + 2] = rgba[i * 4 + 1]; // G
            iconArgb_[i * 4 + 3] = rgba[i * 4 + 2]; // B
        }
        stbi_image_free(rgba);
    }

    static void onSniMethodCall(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                const gchar* methodName, GVariant*, GDBusMethodInvocation* invocation,
                                gpointer userData) {
        auto* self = static_cast<LinuxGioTray*>(userData);
        if (g_strcmp0(methodName, "Activate") == 0) {
            if (self->onOpen_) self->onOpen_();
        } else if (g_strcmp0(methodName, "SecondaryActivate") == 0) {
            if (self->onQuit_) self->onQuit_();
        }
        g_dbus_method_invocation_return_value(invocation, nullptr);
    }

    static GVariant* onSniGetProperty(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                      const gchar* propName, GError**, gpointer userData) {
        auto* self = static_cast<LinuxGioTray*>(userData);
        if (g_strcmp0(propName, "Category") == 0)   return g_variant_new_string("ApplicationStatus");
        if (g_strcmp0(propName, "Id") == 0)         return g_variant_new_string("com.kennyslabs.wakuctl");
        if (g_strcmp0(propName, "Title") == 0)      return g_variant_new_string("Waku Controller");
        if (g_strcmp0(propName, "Status") == 0)     return g_variant_new_string("Active");
        if (g_strcmp0(propName, "IconName") == 0)   return g_variant_new_string("");
        if (g_strcmp0(propName, "ItemIsMenu") == 0) return g_variant_new_boolean(FALSE);
        if (g_strcmp0(propName, "Menu") == 0)       return g_variant_new_object_path("/MenuBar");
        if (g_strcmp0(propName, "IconPixmap") == 0) {
            GVariantBuilder arr;
            g_variant_builder_init(&arr, G_VARIANT_TYPE("a(iiay)"));
            if (!self->iconArgb_.empty()) {
                GBytes* bytes = g_bytes_new(self->iconArgb_.data(), self->iconArgb_.size());
                GVariant* ay = g_variant_new_from_bytes(G_VARIANT_TYPE("ay"), bytes, TRUE);
                g_bytes_unref(bytes);
                g_variant_builder_add(&arr, "(ii@ay)", self->iconW_, self->iconH_, ay);
            }
            return g_variant_builder_end(&arr);
        }
        return nullptr;
    }

    static void onMenuMethodCall(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                 const gchar* methodName, GVariant* params, GDBusMethodInvocation* invocation,
                                 gpointer userData) {
        auto* self = static_cast<LinuxGioTray*>(userData);
        if (g_strcmp0(methodName, "GetLayout") == 0) {
            GVariantBuilder rootProps;
            g_variant_builder_init(&rootProps, G_VARIANT_TYPE("a{sv}"));
            g_variant_builder_add(&rootProps, "{sv}", "children-display", g_variant_new_string("submenu"));

            GVariantBuilder children;
            g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
            g_variant_builder_add(&children, "v",
                g_variant_new("(i@a{sv}@av)", 1, buildMenuItemProps("Open"), buildEmptyChildren()));
            g_variant_builder_add(&children, "v",
                g_variant_new("(i@a{sv}@av)", 2, buildMenuItemProps("Exit"), buildEmptyChildren()));

            GVariant* layout = g_variant_new("(i@a{sv}@av)", 0,
                g_variant_builder_end(&rootProps), g_variant_builder_end(&children));
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(u@(ia{sv}av))", 1u, layout));
            return;
        }
        if (g_strcmp0(methodName, "GetGroupProperties") == 0) {
            GVariantBuilder arr;
            g_variant_builder_init(&arr, G_VARIANT_TYPE("a(ia{sv})"));
            g_variant_builder_add(&arr, "(i@a{sv})", 1, buildMenuItemProps("Open"));
            g_variant_builder_add(&arr, "(i@a{sv})", 2, buildMenuItemProps("Exit"));
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(@a(ia{sv}))", g_variant_builder_end(&arr)));
            return;
        }
        if (g_strcmp0(methodName, "Event") == 0) {
            gint32 id = 0;
            const gchar* eventId = nullptr;
            g_variant_get(params, "(i&svu)", &id, &eventId, nullptr, nullptr);
            if (g_strcmp0(eventId, "clicked") == 0) {
                if (id == 1 && self->onOpen_) self->onOpen_();
                if (id == 2 && self->onQuit_) self->onQuit_();
            }
            g_dbus_method_invocation_return_value(invocation, nullptr);
            return;
        }
        if (g_strcmp0(methodName, "AboutToShow") == 0) {
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", FALSE));
            return;
        }
        g_dbus_method_invocation_return_value(invocation, nullptr);
    }

    static GVariant* onMenuGetProperty(GDBusConnection*, const gchar*, const gchar*, const gchar*,
                                       const gchar* propName, GError**, gpointer) {
        if (g_strcmp0(propName, "Version") == 0) return g_variant_new_uint32(3);
        if (g_strcmp0(propName, "Status") == 0)  return g_variant_new_string("normal");
        return nullptr;
    }

    std::function<void()> onOpen_;
    std::function<void()> onQuit_;
    GDBusConnection* bus_ = nullptr;
    GDBusNodeInfo* sniIntrospection_ = nullptr;
    GDBusNodeInfo* menuIntrospection_ = nullptr;
    guint sniRegId_ = 0;
    guint menuRegId_ = 0;
    guint ownerId_ = 0;
    int iconW_ = 0;
    int iconH_ = 0;
    std::vector<std::uint8_t> iconArgb_;
};

} // namespace

std::unique_ptr<SystemTray> createSystemTray() {
    return std::make_unique<LinuxGioTray>();
}

} // namespace waku

#else

namespace waku {
namespace {
class NoopTray final : public SystemTray {
public:
    bool init(std::function<void()>, std::function<void()>) override { return false; }
    void pollEvents() override {}
    void shutdown() override {}
};
} // namespace

std::unique_ptr<SystemTray> createSystemTray() {
    return std::make_unique<NoopTray>();
}
} // namespace waku

#endif
