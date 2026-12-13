#pragma once

#include <ohs/log/logger.hpp>

// Logger único de la aplicación (VS-05.5), definido en main.cpp y compartido
// por las unidades de la interfaz; asíncrono, no usar en el callback de audio.
extern ohs::log::Logger app_logger;
