#include "mixer_panel.hpp"

#include "crossfader.hpp"
#include "level_meter.hpp"
#include "themed_slider.hpp"

#include <wx/fileconf.h>

#include <algorithm>
#include <cstdint>

namespace ohs::ui {

namespace {

// Umbral de clipping del master (VS-07.2): cerca del techo del limitador (0.95)
// se considera saturación en la práctica. Se evalúa sobre el nivel crudo.
constexpr float kClipThreshold = 0.995F;

// Valor [0,1] a porcentaje entero: formato de las claves audio/* de config y de
// la etiqueta de volumen (paridad con los wxSlider antiguos, que eran 0..100).
int Percent(const double value)
{
    return static_cast<int>(value * 100.0 + 0.5);
}

// Etiqueta estática con el color del tema (los hijos no heredan el foreground
// del panel temático).
wxStaticText* MakeLabel(wxWindow* parent, const wxString& text,
                        const std::uint32_t color = kDefaultTheme.text_secondary)
{
    auto* label = new wxStaticText(parent, wxID_ANY, text);
    label->SetForegroundColour(Theme::Color(color));
    return label;
}

} // namespace

MixerPanel::MixerPanel(wxWindow* parent, ohs::app::PlaybackService& service, wxFileConfig& config)
    : wxPanel(parent, wxID_ANY)
    , service_(service)
    , config_(config)
{
    // VS-08.5 etapa 1: el contenedor adopta el tema; las secciones solo cambian
    // de fondo si VS-08.4 pide superficies separadas.
    ApplyTheme(this);
    auto* root = new wxBoxSizer(wxVERTICAL);
    auto* title_label = MakeLabel(this, "Mixer", kDefaultTheme.text_primary);
    root->Add(title_label, 0, wxBOTTOM, 4);

    auto* volume_row = new wxBoxSizer(wxHORIZONTAL);
    volume_row->Add(MakeLabel(this, "Volumen:"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    volume_slider_ = new ThemedSlider(this);
    volume_slider_->SetAccessibleLabel(wxString::FromUTF8("Volumen master"));
    volume_slider_->SetValue(service_.volume());
    volume_slider_->Bind(wxEVT_SLIDER, [this](auto&) { OnVolumeChanged(); });
    volume_row->Add(volume_slider_, 1, wxALIGN_CENTRE_VERTICAL);
    volume_label_ = MakeLabel(this, wxString::Format("%d%%", Percent(volume_slider_->GetValue())),
                              kDefaultTheme.text_primary);
    volume_row->Add(volume_label_, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, 4);
    root->Add(volume_row, 0, wxEXPAND | wxBOTTOM, 6);

    // Bus cue lógico (VS-02.7): en columna para que ambas preescuchas quepan
    // completas en la anchura compacta del mixer.
    auto* cue_column = new wxBoxSizer(wxVERTICAL);
    cue_a_ = new wxCheckBox(this, wxID_ANY, "Cue A (preescucha)");
    cue_a_->SetForegroundColour(Theme::Color(kDefaultTheme.text_primary));
    cue_a_->SetValue(service_.channel_cue(0));
    cue_a_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnCueChanged(0, cue_a_); });
    cue_column->Add(cue_a_, 0, wxBOTTOM, 4);
    cue_b_ = new wxCheckBox(this, wxID_ANY, "Cue B (preescucha)");
    cue_b_->SetForegroundColour(Theme::Color(kDefaultTheme.text_primary));
    cue_b_->SetValue(service_.channel_cue(1));
    cue_b_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnCueChanged(1, cue_b_); });
    cue_column->Add(cue_b_, 0);
    root->Add(cue_column, 0, wxBOTTOM, 6);

    // Faders y crossfader (VS-02.4/02.5): sección avanzada que el modo evento oculta.
    faders_section_ = new wxBoxSizer(wxVERTICAL);
    auto* fader_row = new wxBoxSizer(wxHORIZONTAL);
    fader_row->Add(MakeLabel(this, "A"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    fader_a_ = new ThemedSlider(this, ThemedSlider::Orientation::kHorizontal, wxID_ANY,
                                wxDefaultPosition, wxDefaultSize, kDefaultTheme, DeckRole::kA);
    fader_a_->SetAccessibleLabel("Fader deck A");
    fader_a_->SetValue(service_.channel_gain(0));
    fader_a_->Bind(wxEVT_SLIDER, [this](auto&) { OnFaderChanged(0, fader_a_); });
    fader_row->Add(fader_a_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 8);
    fader_row->Add(MakeLabel(this, "B"), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
    fader_b_ = new ThemedSlider(this, ThemedSlider::Orientation::kHorizontal, wxID_ANY,
                                wxDefaultPosition, wxDefaultSize, kDefaultTheme, DeckRole::kB);
    fader_b_->SetAccessibleLabel("Fader deck B");
    fader_b_->SetValue(service_.channel_gain(1));
    fader_b_->Bind(wxEVT_SLIDER, [this](auto&) { OnFaderChanged(1, fader_b_); });
    fader_row->Add(fader_b_, 1, wxALIGN_CENTRE_VERTICAL);
    faders_section_->Add(fader_row, 0, wxEXPAND | wxBOTTOM, 6);

    // Las marcas A/B y el punto central viven DENTRO del Crossfader (etapa 4),
    // así que la fila ya no añade etiquetas externas.
    auto* cross_row = new wxBoxSizer(wxHORIZONTAL);
    crossfader_ = new Crossfader(this);
    crossfader_->SetAccessibleLabel(wxString::FromUTF8("Crossfader (0: solo deck A, 1: solo deck B)"));
    crossfader_->SetValue(service_.crossfader_position());
    crossfader_->Bind(wxEVT_SLIDER, [this](auto&) { OnCrossfaderChanged(); });
    cross_row->Add(crossfader_, 1, wxALIGN_CENTRE_VERTICAL);
    faders_section_->Add(cross_row, 0, wxEXPAND);
    root->Add(faders_section_, 0, wxEXPAND | wxBOTTOM, 6);

    // Medidores verticales del master y del bus cue (VS-01.8/02.7), con su letra
    // bajo cada barra (la accesible la anuncia SetAccessibleLabel).
    auto* meters_row = new wxBoxSizer(wxHORIZONTAL);
    const auto add_meter = [this, meters_row](LevelMeter*& slot, const wxString& accessible,
                                              const wxString& letter) {
        slot = new LevelMeter(this);
        slot->SetAccessibleLabel(accessible);
        slot->SetMinSize(Theme::Dips(*this, wxSize(20, 140)));
        auto* column = new wxBoxSizer(wxVERTICAL);
        column->Add(slot, 1, wxALIGN_CENTRE_HORIZONTAL);
        column->Add(MakeLabel(this, letter), 0, wxALIGN_CENTRE_HORIZONTAL | wxTOP, 2);
        meters_row->Add(column, 1, wxEXPAND | wxRIGHT, 4);
    };
    add_meter(level_left_, wxString::FromUTF8("Nivel izquierdo (master)"), "L");
    add_meter(level_right_, wxString::FromUTF8("Nivel derecho (master)"), "R");
    add_meter(cue_level_left_, wxString::FromUTF8("Nivel izquierdo del cue"),
              wxString::FromUTF8("Cue L"));
    add_meter(cue_level_right_, wxString::FromUTF8("Nivel derecho del cue"),
              wxString::FromUTF8("Cue R"));
    root->Add(meters_row, 1, wxEXPAND | wxBOTTOM, 6);

    // Indicador de clipping del master (VS-07.2): fuera de faders_section_ para
    // seguir visible en modo evento; color clip del tema.
    clip_label_ = new wxStaticText(this, wxID_ANY, wxString());
    clip_label_->SetForegroundColour(Theme::Color(kDefaultTheme.clip));
    root->Add(clip_label_, 0, wxBOTTOM, 4);

    // Limitador de seguridad del master (VS-02.8): on por defecto, techo fijo.
    limiter_ = new wxCheckBox(this, wxID_ANY, "Limitador de seguridad (master)");
    limiter_->SetForegroundColour(Theme::Color(kDefaultTheme.text_primary));
    limiter_->SetValue(service_.limiter_enabled());
    limiter_->Bind(wxEVT_CHECKBOX, [this](auto&) { OnLimiterChanged(); });
    root->Add(limiter_, 0, wxBOTTOM, 2);

    SetSizer(root);
    SetMinSize(Theme::Dips(*this, wxSize(280, 0)));
    ApplyThemeTree(this, kDefaultTheme.surface_bg, kDefaultTheme.text_primary);

    // Tras unificar los controles nativos se restauran los tres roles de texto:
    // etiquetas secundarias, título/valor primarios y aviso de clipping.
    for (auto* child : GetChildren()) {
        if (auto* label = dynamic_cast<wxStaticText*>(child); label != nullptr) {
            label->SetForegroundColour(Theme::Color(kDefaultTheme.text_secondary));
        }
    }
    title_label->SetForegroundColour(Theme::Color(kDefaultTheme.text_primary));
    volume_label_->SetForegroundColour(Theme::Color(kDefaultTheme.text_primary));
    clip_label_->SetForegroundColour(Theme::Color(kDefaultTheme.clip));
}

void MixerPanel::RefreshMeters()
{
    // Los niveles de cualquier snapshot son del bus master/cue (no del deck):
    // basta leer uno; se usa el deck A.
    const auto view = service_.snapshot(0);

    // Suavizado visual del master: decaimiento en la presentación (7/10 por
    // sondeo), con la misma cuantización a % de las wxGauge para que el decaimiento
    // llegue a cero y no deje repintados ociosos.
    level_left_->SetValue(std::max(Percent(view.level_left), Percent(level_left_->Value()) * 7 / 10) / 100.0);
    level_right_->SetValue(std::max(Percent(view.level_right), Percent(level_right_->Value()) * 7 / 10) / 100.0);

    // CLIP (VS-07.2): sigue el nivel crudo (sin decaimiento) y se apaga al bajar;
    // el suavizado de las barras no se ve afectado.
    const bool clipping = view.level_left >= kClipThreshold || view.level_right >= kClipThreshold;
    if (clipping != clip_active_) {
        clip_active_ = clipping;
        clip_label_->SetLabel(clipping ? wxString::FromUTF8("CLIP") : wxString());
    }

    // El nivel del bus cue se muestra crudo (sin suavizado), como antes.
    cue_level_left_->SetValue(Percent(view.cue_level_left) / 100.0);
    cue_level_right_->SetValue(Percent(view.cue_level_right) / 100.0);
}

void MixerPanel::SetEventMode(const bool simplified)
{
    GetSizer()->Show(faders_section_, !simplified);
    GetSizer()->Layout();
}

void MixerPanel::OnVolumeChanged()
{
    const double gain = volume_slider_->GetValue(); // [0,1]
    service_.set_volume(static_cast<float>(gain));
    const int percent = Percent(gain);
    volume_label_->SetLabel(wxString::Format("%d%%", percent));
    config_.Write("audio/volume", percent);
    config_.Flush();
}

void MixerPanel::OnFaderChanged(const int deck_index, ThemedSlider* slider)
{
    const double gain = slider->GetValue();
    service_.set_channel_gain(deck_index, static_cast<float>(gain));
    const wxString key = deck_index == 1 ? "audio/fader_b" : "audio/fader_a";
    config_.Write(key, Percent(gain));
    config_.Flush();
}

void MixerPanel::OnCrossfaderChanged()
{
    // Solo la posición [0,1]: la curva equal-power la aplica mixer_engine.
    const double position = crossfader_->GetValue();
    service_.set_crossfader(static_cast<float>(position));
    config_.Write("audio/crossfader", Percent(position));
    config_.Flush();
}

void MixerPanel::OnCueChanged(const int deck_index, wxCheckBox* checkbox)
{
    service_.set_channel_cue(deck_index, checkbox->GetValue());
}

void MixerPanel::OnLimiterChanged()
{
    service_.set_limiter_enabled(limiter_->GetValue());
    config_.Write("audio/limiter", limiter_->GetValue() ? 1 : 0);
    config_.Flush();
}

} // namespace ohs::ui
