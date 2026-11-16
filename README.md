# CYD-EYE-OF-RA
A modular ESP32 CYD 2.8-inch cybersecurity firmware developed as a university project, featuring Wi-Fi, BLE, cryptography, network diagnostics, and hardware expansion tools.

## Project Structure
```text
CYD-EYE-OF-RA/
├── .github/
│   ├── workflows/
│   │   └── build.yml
│   └── PULL_REQUEST_TEMPLATE.md
├── main/
│   ├── CMakeLists.txt
│   └── main.cpp
├── components/
│   ├── core/
│   ├── board_hal/
│   ├── ui/
│   ├── wifi_tools/
│   ├── ble_tools/
│   ├── crypto_tools/
│   ├── network_tools/
│   ├── storage/
│   ├── ir/
│   ├── nfc/
│   └── subghz/
├── tests/
├── docs/
│   ├── architecture/
│   ├── hardware/
│   └── test-results/
├── CMakeLists.txt
├── sdkconfig.defaults
├── README.md
└── LICENSE
```

## Contributing (Branch Workflow)
Do **not** commit or push directly to `main`. Always work on a feature branch and open a Pull Request:

```bash
git checkout main
git pull origin main
git checkout -b feat/<component-name>
# make your changes...
git add .
git commit -m "feat(<component>): short description"
git push -u origin feat/<component-name>
```
