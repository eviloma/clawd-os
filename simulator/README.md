# simulator/

Симулятор реалізовано як середовище `sim` у [firmware/](../firmware/README.md#симулятор-і-тести) (D-56): той самий код `src/ui` і `src/core`, заглушки `hal` у `firmware/sim/`, віртуальний час і тач, сценарій дій і PNG-скриншоти кожного екрана.

```bash
cd firmware
pio run -e sim && .pio/build/sim/program build/sim
```

Інтерактивне вікно (SDL2, мишка як тач, клавіші-події) — середовище `sim_window`, ярлик `tools/simulator.cmd`. Інструкція: [docs/emulator-test.md](../docs/emulator-test.md).
