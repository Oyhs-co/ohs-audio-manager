# ADR-013 — sACN (E1.31) sobre UDP como primer protocolo de iluminación

- Estado: aceptado
- Fecha: 2026-12-12
- Slice: VS-04.3

## Contexto

La Fase 04 exige elegir UN primer protocolo de salida de iluminación (§12: "No implementar varios protocolos simultáneamente"). El hardware DMX real no está disponible todavía (§2.3): no hay fixtures ni adaptador USB-DMX. Los candidatos eran DMX512 (serie), Art-Net (UDP), sACN/E1.31 (UDP) y OSC.

## Decisión

Implementar **sACN (ANSI E1.31) sobre UDP** como primer protocolo, con salida por unicast a un host/port configurado.

## Alternativas

- **DMX512 por adaptador serie:** estándar físico original; requiere adaptador USB-DMX (hardware inexistente hoy) y drivers específicos por adaptador → no testeable sin hardware.
- **Art-Net sobre UDP:** equivalente en testabilidad; protocolo más antiguo, sin las garantías de prioridad/sync de E1.31.
- **OSC:** más genérico, no es el transporte nativo de datos DMX.

## Consecuencias

- Positivas: testeable sin hardware (paquete de 638 bytes bien definido + receptor UDP de loopback en los tests); mismo formato que un bridge sACN→DMX real; prioridad y universo nativos del estándar.
- Negativas: requiere bridge sACN→DMX para salir a los fixtures; multicast no implementado en este slice (unicast al bridge).
- Neutras: la interfaz `SacnSender`/`build_data_packet` aísla el protocolo; añadir Art-Net en el futuro sería un nuevo packetizer detrás de la misma frontera.
