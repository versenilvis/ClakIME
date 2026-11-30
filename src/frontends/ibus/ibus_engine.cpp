#include "ibus_engine.h"

// --- GObject IBusEngine subclass ---

typedef struct _ClakIBusEngine ClakIBusEngine;
typedef struct _ClakIBusEngineClass ClakIBusEngineClass;

struct _ClakIBusEngine {
    IBusEngine parent;
    clak::ibus_fe::ClakIbusSession* session;
};

struct _ClakIBusEngineClass {
    IBusEngineClass parent;
};

G_DEFINE_TYPE(ClakIBusEngine, clak_ibus_engine, IBUS_TYPE_ENGINE)

static void clak_ibus_engine_init(ClakIBusEngine* self) {
    self->session = new clak::ibus_fe::ClakIbusSession(IBUS_ENGINE(self));
}

static void clak_ibus_engine_destroy(IBusObject* obj) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(obj);
    if (self->session) {
        delete self->session;
        self->session = nullptr;
    }
    IBUS_OBJECT_CLASS(clak_ibus_engine_parent_class)->destroy(obj);
}

static gboolean clak_ibus_process_key_event(IBusEngine* engine, guint keyval, guint keycode, guint state) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    return self->session ? self->session->processKeyEvent(keyval, keycode, state) : FALSE;
}

static void clak_ibus_focus_in(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->focusIn();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->focus_in(engine);
}

static void clak_ibus_focus_out(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->focusOut();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->focus_out(engine);
}

static void clak_ibus_reset(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->reset(false);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->reset(engine);
}

static void clak_ibus_enable(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->enable();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->enable(engine);
}

static void clak_ibus_disable(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->disable();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->disable(engine);
}

static void clak_ibus_set_capabilities(IBusEngine* engine, guint caps) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->setCapabilities(caps);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->set_capabilities(engine, caps);
}

static void clak_ibus_set_surrounding_text(IBusEngine* engine, IBusText* text, guint cursor_pos, guint anchor_pos) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->setSurroundingText(text, cursor_pos, anchor_pos);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->set_surrounding_text(engine, text, cursor_pos, anchor_pos);
}

static void clak_ibus_property_activate(IBusEngine* engine, const gchar* prop_name, guint prop_state) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->propertyActivate(prop_name, prop_state);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->property_activate(engine, prop_name, prop_state);
}

static void clak_ibus_engine_class_init(ClakIBusEngineClass* klass) {
    IBusObjectClass* obj_class = IBUS_OBJECT_CLASS(klass);
    obj_class->destroy = clak_ibus_engine_destroy;

    IBusEngineClass* engine_class = IBUS_ENGINE_CLASS(klass);
    engine_class->process_key_event = clak_ibus_process_key_event;
    engine_class->focus_in = clak_ibus_focus_in;
    engine_class->focus_out = clak_ibus_focus_out;
    engine_class->reset = clak_ibus_reset;
    engine_class->enable = clak_ibus_enable;
    engine_class->disable = clak_ibus_disable;
    engine_class->set_capabilities = clak_ibus_set_capabilities;
    engine_class->set_surrounding_text = clak_ibus_set_surrounding_text;
    engine_class->property_activate = clak_ibus_property_activate;
}
