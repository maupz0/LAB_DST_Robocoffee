# LAB_DST_Robocoffee

Source code and supporting files for **Robocoffee**, a table-side coffee delivery system built on the OAK9 differential-drive mobile robot, developed in the Laboratorio de Desarrollo de Soluciones Tecnológicas (LabDST) at ITESO, Fall 2026.

The system combines an information server, a Smart Cup-holder Module (ESP32 with a load cell) and the OAK9 robot. The server coordinates the app and the robot, and receives `CUP_PRESENT` / `CUP_ABSENT` events from the cup-holder over Wi-Fi (HTTP).

## Repository structure

| Folder / file | Content |
|---|---|
| `Assembly/` | CAD files (SolidWorks): SLDPRT2026, module structure and general dimensions |
| `server/` | Information server (FastAPI): orders, robot state machine and cup-holder events |
| `testing/` | Scripts used to move, calibrate and test the OAK9 (straight-line and turn tests, IMU calibration, plots) |
| `oak9lib-main/` | OAK9 Python library provided by the course instructors to control the robot (see its own `LICENSE`) |
| `load_cell_module/` | Load cell code and schematic diagram |
| `Data/` | Data and results of the tests |
| `Plots/` | Plots generated from the experiments and the respective codes used |
| `Matlab Sim/` | Simulated trajectory of the OAK9 (MATLAB) |
| `Industrial Part Files/` | Files and results of the industrial ambit |
| `Paper_Final/` | Final version of the paper |
| `Template/`, `txt/` | Paper template and drafts |

## Running the server

Requires Python 3.10 or newer.

```bash
pip install -e oak9lib-main
pip install fastapi uvicorn
cd server
uvicorn main:app --reload
```

Then open `http://localhost:8000/docs` to try the endpoints. To accept connections from other devices (for example the ESP32), add `--host 0.0.0.0`.

Main endpoints: `GET /status`, `POST /orders`, `GET /orders`, `GET /orders/{id}`, `POST /cup`, `POST /robot/reset`.

> In the current version the robot motion is simulated inside the server with timers. Real OAK9 commands are sent through the library in `oak9lib-main/`.

## Load Cell Module

Code Load cell, developed using an ESP32 and the HX711 sensor. It measures the weight of the cup, identifies the type of coffee based on predefined weight ranges, and sends the information to the server via Wi-Fi.
The schematic includes a load cell connected to the HX711 amplifier and ADC, an ESP32-WROOM-32 microcontroller for data processing and wireless communication, a USB-C charging interface, a 3.7 V battery, an MT3608 boost converter, a power switch, and an RGB LED for visual indication.

Code implementation requires adjustments according to the hardware specifications of the selected components and the software architecture. Load cell calibration can be performed using any of the example sketches included in the HX711 Arduino Library, applying known reference weights to establish the appropriate measurement ranges.

For network connectivity, the SSID and corresponding password must be configured in the .ino source file. Furthermore, a static IP address must be assigned to the module to enable proper identification and communication with the server.

## Assembly

Here you will find the CAD files that where used to manufacture the structure of the Smart_CupHolder. Most of the files are developed in Solidworks 2026. Either way the .stl file of each component is uploaded and a technical draw of the general dimensions.

CAD files, using the software SolidWorks 2026 the structure of the Smart_CupHolder where designed. The tolerances may depend on the configuration of the 3D printer in question, for this proyecto a tolerance of +-0.5mm was considered. The filament is up to personal preferences. The general dimensions specified in the technical drawing included in the PDF document must be taken into account to avoid tipping or unstable structures.

## Authors

Adrián R. Oviedo Norieda, Alexis E. Hernández Paredes, César A. Solano Chávez, Mauricio Pérez Narváez and Raúl Bracamontes Plasencia. Supervised by Jorge A. Lizárraga and Graciela Baca, with Luis Enrique González-Jiménez and Luis F. Luque-Vega.
