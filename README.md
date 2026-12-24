# NetworkScanner

A desktop program for Windows and Linux that finds the devices in a network and monitors them.
Written in C++23 with Qt 6 and CMake.

<!-- Save the picture as docs/screenshot.png -->
![NetworkScanner](docs/screenshot.png)

## Features

- **Discovery:** pings a whole subnet, for example `192.168.1.0/24`, with up to 100 requests open at the same time
- **Device details:** name, uptime and interface table through SNMP v2c
- **Traffic:** incoming and outgoing Mbit/s, calculated from the interface counters every 10 seconds
- **Device names:** from SNMP or a reverse DNS lookup
- **Auto refresh:** checks the network again every 10 seconds, shows new devices and marks missing ones in red
- **Log file:** one line per request, `[time] [client] command [status]`

## How it works

The program has three threads: one for the window, one for all network work and one for the log file.

```mermaid
flowchart TB
    subgraph gui["GUI thread"]
        window["MainWindow"]
        model["DeviceTableModel"]
    end
    subgraph net["Network thread"]
        controller["ScanController"]
        tracker["RequestTracker<br/>limit, timeout, retry"]
        pinger["IPinger<br/>WindowsPinger / LinuxPinger"]
        snmp["SnmpClient + SnmpCodec"]
        walk["InterfaceWalk + CounterCalculator"]
    end
    subgraph log["Log thread"]
        logger["Logger"]
    end
    file[("scanner.log")]
    devices(["Routers, switches, printers, PCs"])

    window -- "signal: start scan" --> controller
    controller -- "signal: device data" --> model
    model --> window
    controller <--> tracker
    controller <--> walk
    tracker <--> pinger
    tracker <--> snmp
    pinger <-- "ICMP" --> devices
    snmp <-- "SNMP, UDP 161" --> devices
    controller -- "queue" --> logger
    logger --> file
```

One device during a scan:

```mermaid
sequenceDiagram
    participant W as MainWindow
    participant C as ScanController
    participant T as RequestTracker
    participant D as Device
    W->>C: start scan
    C->>T: ping
    T->>D: ICMP echo request
    Note over T,D: no answer in 1 s: up to 3 attempts
    D-->>T: ICMP echo reply
    T-->>C: latency
    C-->>W: device found
    C->>T: SNMP GET name, uptime
    T->>D: UDP 161
    D-->>T: values
    T-->>C: name, uptime
    loop until the interface table ends
        C->>T: SNMP GETBULK, 10 rows
        T->>D: UDP 161
        D-->>T: rows
        T-->>C: counters
    end
    C-->>W: name, uptime, traffic
```

SNMP is read again every 10 seconds. Two counter readings give the traffic, so it appears after the second one.

## Design decisions

- **One event loop for the network.** A scan is mostly waiting for replies. One thread with non-blocking requests
  handles hundreds of them, and it is the only one that uses the network objects.
- **`RequestTracker` for every request.** Ping and UDP packets can get lost. The tracker limits the open requests
  to 100 and handles the timeout (1 s) and the attempts (3) in one place.
- **`std::expected` for results.** A request returns its value or the reason for the failure, which becomes the
  status in the log.
- **Own SNMP encoder and decoder.** It works on bytes only, so it can be tested directly.
  It checks every length and rejects damaged packets with a message.
- **Counter wraparound.** 32-bit counters start again at 0. Unsigned subtraction gives the correct difference across
  one wrap. After a device restart, the old reading is discarded.
- **Native ping.** `IPinger` is the common interface for two versions: `IcmpSendEcho2` on Windows and an ICMP socket
  on Linux.
- **Logger with its own thread.** The network thread keeps running while the disk is busy. `BlockingQueue` passes the
  lines on, and all remaining lines are written when the program closes.

## Build

Requirements:

- Qt 6.8 or newer
- CMake 3.24 or newer
- A compiler with `std::expected`: Visual Studio 2022 or GCC 13
- Internet access for the first configure, which downloads GoogleTest

### Windows

In Visual Studio 2022: **File > Open > Folder**, set `QT_ROOT` in `CMakePresets.json` to your Qt folder, choose
`scanner_app.exe` and press F5.

Or in the *x64 Native Tools Command Prompt*:

```
cmake --preset windows-msvc -DQT_ROOT=C:/Qt/6.8.3/msvc2022_64
cmake --build build/windows-msvc
```

The build copies the needed Qt DLLs next to the program.

### Linux

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DQT_ROOT=$HOME/Qt/6.8.3/gcc_64
cmake --build build --parallel
```

Allow ping for normal users:

```
sudo sysctl -w net.ipv4.ping_group_range="0 2147483647"
```

### CMake variables

| Variable | Meaning | Default |
|---|---|---|
| `QT_ROOT` | Qt folder | empty, CMake searches for Qt |
| `OUTPUT_DIR` | folder for the programs | build folder |

## Tests

GoogleTest covers the SNMP encoder and decoder, the interface table, the counters, the request tracker and the logger.

```
ctest --test-dir build --output-on-failure
```

With the Windows preset, the folder is `build/windows-msvc`.

## Test SNMP on your own PC

Uptime and traffic need a device with SNMP. On Ubuntu, also in WSL, this creates one:

```
sudo apt install snmpd
printf 'agentaddress udp:161\nrocommunity public\nsysName test-router\n' | sudo tee /etc/snmp/snmpd.conf
sudo service snmpd restart
hostname -I
```

Then scan the network of the address that the last command prints. This replaces the existing `snmpd.conf`.

## Supported range

- IPv4 networks from `/16` to `/30`
- SNMP v2c with the community `public`
- Traffic up to about 3.4 Gbit/s per interface (32-bit counters)
