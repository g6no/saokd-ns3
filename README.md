# SAOKD: Server-Assisted Oblivious Key Distribution for IoT

This repository contains the simulation scripts and reproducibility artifacts for the paper: **"Server-Aided Oblivious Key Distribution for Resource-Constrained Post-Quantum IoT Devices."**

The project provides experimental validation for the SAOKD protocol using discrete-event network simulation (**ns-3**) to measure End-to-End latency, protocol overhead, and feasibility on constrained IoT networks.

## Repository Structure

```text
├── ns3-simulation/
│   ├── saokd-sim.cc           # The main ns-3 simulation script
│   └── saokd-animation.xml    # Pre-generated trace file for NetAnim
└── README.md
````

-----

## Part 1: Network Simulation (ns-3)

This script simulates the handshake latency, bandwidth usage, and ARP overhead on a constrained 1 Mbps 6LoWPAN link.

### Prerequisites

  * **ns-3** (Tested on version 4.6)
  * **NetAnim** (For visualization, optional)

### How to Run

1.  Copy `saokd-sim.cc` to the `scratch/` directory of your ns-3 installation.
2.  Run the simulation: `./ns3 run scratch/saokd-sim`
3.  **Output:** The simulation will output the event logs to the console and generate `saokd-animation.xml`.

### Visualizing Results

1.  Open **NetAnim**.
2.  Load the generated `saokd-animation.xml` file.
3.  The trace validates our earlier findings.