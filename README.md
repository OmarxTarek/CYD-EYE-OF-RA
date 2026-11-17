# CYD-EYE-OF-RA
A modular ESP32 CYD 2.8-inch cybersecurity firmware developed as a university project, featuring Wi-Fi, Bluetooth, cryptography, storage, and hardware expansion tools.

## Project Structure
```text
CYD-Security-Firmware/
├── main/
│   ├── CMakeLists.txt
│   └── main.cpp
├── components/
│   ├── core/
│   ├── ui/
│   ├── wifi/
│   ├── bluetooth/
│   ├── crypto/
│   ├── storage/
│   └── hardware/
├── docs/
├── tests/
├── .github/
│   ├── workflows/
│   │   └── build.yml
│   └── PULL_REQUEST_TEMPLATE.md
├── CMakeLists.txt
├── README.md
└── LICENSE
```

## Contributing (Branch Workflow)
Do **not** commit or push directly to `main`. Always work on your branch and open a Pull Request:

```bash
git checkout main
git pull origin main
git checkout -b <your-branch>
# make your changes...
git add .
git commit -m "feat(<component>): short description"
git push -u origin <your-branch>
```
