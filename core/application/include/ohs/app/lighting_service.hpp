#pragma once

#include <ohs/lighting/fixture.hpp>
#include <ohs/lighting/repository.hpp>
#include <ohs/lighting/sacn.hpp>
#include <ohs/lighting/scene.hpp>
#include <ohs/lighting/sequence.hpp>

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace ohs::app {

// Resultado de un envío de escena (VS-06.5): la UI nunca debe silenciar fallos UDP.
struct SceneSendSummary
{
    int universes_sent{0};
    int universes_failed{0};
};

// Fachada de iluminación sobre lighting_engine (VS-06.5). La presentación solo
// habla con este servicio: nada de wxWidgets ni de audio_engine aquí; la
// sincronización con música llega en VS-09.3.
class LightingService
{
public:
    // Segunda conexión SQLite al MISMO library.db (decisión VS-04.1: tablas de
    // iluminación propias IF NOT EXISTS); aceptable en esta fase porque todo el
    // acceso ocurre desde el hilo de UI, nunca desde el callback de audio.
    LightingService(const std::filesystem::path& db_path, std::string sacn_host,
                    std::uint16_t sacn_port);

    LightingService(const LightingService&) = delete;
    LightingService& operator=(const LightingService&) = delete;

    // Cambia el destino sACN. Detiene cualquier secuencia en curso y recrea el
    // emisor (SacnSender no admite reconfiguración tras construirse).
    void set_destination(const std::string& host, std::uint16_t port);
    [[nodiscard]] const std::string& destination_host() const noexcept;
    [[nodiscard]] std::uint16_t destination_port() const noexcept;

    // Fixtures: CRUD delegado en el repositorio.
    [[nodiscard]] std::expected<std::vector<ohs::lighting::Fixture>, ohs::lighting::LightingError>
    list_fixtures() const;
    [[nodiscard]] std::expected<std::int64_t, ohs::lighting::LightingError>
    create_fixture(const ohs::lighting::Fixture& fixture);
    [[nodiscard]] std::expected<void, ohs::lighting::LightingError>
    update_fixture(const ohs::lighting::Fixture& fixture);
    [[nodiscard]] std::expected<void, ohs::lighting::LightingError> delete_fixture(std::int64_t id);

    // Escenas.
    [[nodiscard]] std::expected<std::vector<ohs::lighting::Scene>, ohs::lighting::LightingError>
    list_scenes() const;
    [[nodiscard]] std::expected<std::int64_t, ohs::lighting::LightingError>
    create_scene(const std::string& name);
    [[nodiscard]] std::expected<void, ohs::lighting::LightingError> delete_scene(std::int64_t id);

    // Reemplaza el contenido de la escena con un canal por cada canal DMX de cada
    // fixture, todos con el mismo `value` (captura por defecto del panel provisional).
    [[nodiscard]] std::expected<int, ohs::lighting::LightingError>
    assign_fixture_channels(std::int64_t scene_id, std::uint8_t value);

    // Aplica la escena ahora y envía por sACN cada universo que la escena toque.
    [[nodiscard]] std::expected<SceneSendSummary, ohs::lighting::LightingError>
    apply_scene_now(std::int64_t scene_id);

    // Secuencia con TODAS las escenas en orden alfabético (el de list_scenes);
    // repetitions 0 = en bucle hasta stop_sequence(). false si no hay escenas o
    // ya hay una secuencia en marcha.
    [[nodiscard]] bool start_sequence(int step_duration_ms, int repetitions = 0);
    void stop_sequence();
    [[nodiscard]] bool sequence_running() const noexcept;

private:
    std::string sacn_host_;
    std::uint16_t sacn_port_{0};
    std::string source_name_{"OHS Audio Manager"};
    std::array<std::uint8_t, 16> cid_{};
    // Orden de miembros = orden inverso de destrucción: el reproductor (hilo)
    // se detiene y destruye antes que el emisor y el repositorio que referencia.
    ohs::lighting::LightingRepository repository_;
    std::unique_ptr<ohs::lighting::SacnSender> sender_;
    std::unique_ptr<ohs::lighting::SequencePlayer> player_;
};

} // namespace ohs::app
