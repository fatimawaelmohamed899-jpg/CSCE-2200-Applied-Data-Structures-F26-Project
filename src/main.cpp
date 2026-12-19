// CLI for the telemetry framework. It uses the project's own structures:
// SignalSource/CsvReader, Sampler + CircularBuffer, SlidingWindow, SensorHashMap,
// DeltaEncoder + HuffmanTree (via TelemetryCompressor) and Queue.
#include <iostream>
#include <fstream>
#include <cstdint>
#include "../include/TelemetryCompressor.hpp"
#include "../include/Sampler.hpp"
#include "../include/SlidingWindow.hpp"
#include "../include/HashMap.hpp"
#include "../include/Queue.hpp"

static const char* CSV_PATH = "data/sample_telemetry.csv";

// The whole CSV file is kept in one static array, because CsvReader parses text that is already in memory.
static char csvText[16384];
static usize csvLen = 0;

// Reads the file once into csvText. Returns false if it cannot be opened or is empty.
static bool loadCsvFile() {
    std::ifstream f(CSV_PATH, std::ios::binary);
    if (!f.is_open()) return false;
    f.read(csvText, sizeof(csvText));
    csvLen = (usize)f.gcount();
    return csvLen > 0;
}

// Reads a menu number safely: bad input (letters) is cleared instead of looping forever.
// Returns 0 (exit) at end of input and -1 for invalid input.
static int readInt() {
    int x;
    if (!(std::cin >> x)) {
        if (std::cin.eof()) return 0;
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        return -1;
    }
    return x;
}

// Option 5: Sampler -> ring buffers -> SlidingWindow -> hash map alarms.
static void runSensorPipeline() {
    const char* names[3] = {"TEMP-0", "ACCEL-1", "VOLT-2"};
    const double lows[3]  = {240, 900, 3280};
    const double highs[3] = {260, 1150, 3310};

    Sampler<16, 3> sampler;
    SlidingWindow<5> windows[3];
    SensorHashMap map;
    int alarms[3] = {0, 0, 0};

    for (int i = 0; i < 3; ++i) {
        sampler.addChannel((unsigned char)i, 0, SignalSource::fromCsv(csvText, csvLen, (unsigned char)i));
        map.addSensor(names[i], lows[i], highs[i]);
    }

    // Run until every channel has used up its CSV data (the cap stops an endless loop).
    for (int t = 0; t < 1000; ++t) {
        sampler.tick();
        for (int i = 0; i < 3; ++i) {
            short v;
            while (sampler.buffer((unsigned char)i)->pop(v)) {
                windows[i].add(v);
                bool alarmNow = false;
                // Alarms are checked on the smoothed value so one spike does not trigger them.
                map.addReading(names[i], windows[i].getAverage(), alarmNow);
                if (alarmNow) alarms[i]++;
            }
        }
        if (!sampler.hasFlag(0, FLAG_ACTIVE) && !sampler.hasFlag(1, FLAG_ACTIVE) && !sampler.hasFlag(2, FLAG_ACTIVE)) break;
    }

    std::cout << "\nSensor    Readings  Mean     Min      Max      WindowMin WindowMax Alarms\n";
    for (int i = 0; i < 3; ++i) {
        SensorStats s;
        map.get(names[i], s);
        std::cout << names[i] << "    " << s.sampleCount << "        " << s.mean() << "    " << s.minimum
                  << "    " << s.maximum << "    " << windows[i].getMin() << "       " << windows[i].getMax()
                  << "       " << alarms[i] << "\n";
    }
    std::cout << "Ticks simulated: " << sampler.tickCount() << "\n";
}

// Option 6: split the compressed data into packets and send them through a bounded queue.
static void runRadioQueue(const CompressionStats& st) {
    const int payload = 12, queueCap = 8, ticksPerPacket = 4;
    Queue<uint8_t, queueCap> q;
    int packets = (st.compressedBytes + payload - 1) / payload, dropped = 0, sent = 0;
    for (int i = 0; i < packets; ++i) if (!q.enqueue((uint8_t)i)) dropped++;
    std::cout << "\nPackets: " << packets << " (" << payload << " bytes each), queue holds " << queueCap << "\n";
    for (int tick = 0; !q.isEmpty(); ++tick) {
        if (tick % ticksPerPacket == 0) { uint8_t p; q.dequeue(p); sent++; }
    }
    std::cout << "Sent: " << sent << "  Dropped (queue full): " << dropped << "\n";
}

int main() {
    TelemetryCompressor compressor;
    int16_t samples[MAX_SAMPLES] = {0};
    uint8_t count = 0;
    CompressionStats lastStats = {0, 0, 0, 0, 0, 0.0f};
    int choice = -1;

    while (choice != 0) {
        std::cout << "\n=== Telemetry Compression CLI ===\n"
                  << "1. Load one sensor from " << CSV_PATH << "\n"
                  << "2. Generate sample sensor data\n"
                  << "3. Run Delta + Huffman Compression\n"
                  << "4. Show Raw vs. Delta values\n"
                  << "5. Run all sensors: sampler, filter and alarms\n"
                  << "6. Send compressed data through the radio queue\n"
                  << "0. Exit\nChoice: ";
        choice = readInt();

        if (choice == 1) {
            if (csvLen == 0 && !loadCsvFile()) { std::cout << "Could not open " << CSV_PATH << "\n"; continue; }
            std::cout << "Sensor id (0-255): ";
            int id = readInt();
            if (id < 0 || id > 255) { std::cout << "Invalid sensor id.\n"; continue; }
            // CsvReader skips the header and blank lines and counts malformed lines.
            CsvReader reader(csvText, csvLen);
            CsvRecord rec;
            count = 0;
            while (count < MAX_SAMPLES && reader.nextForSensor((unsigned char)id, rec)) samples[count++] = rec.value;
            std::cout << "Loaded " << (int)count << " samples for sensor " << id
                      << " (" << reader.badLines() << " bad lines skipped).\n";
        }
        else if (choice == 2) {
            count = 20;
            int16_t temp = 250;
            for (uint8_t i = 0; i < count; ++i) { if (i % 3 == 0) temp += 1; samples[i] = temp; }
            std::cout << "Generated " << (int)count << " simulated samples.\n";
        }
        else if (choice == 3 || choice == 4) {
            if (count == 0) { std::cout << "Load or generate data first!\n"; continue; }
            lastStats = compressor.compress(samples, count);
            if (choice == 3) {
                std::cout << "\n--- Compression Results ---\n"
                          << "Samples         : " << (int)lastStats.sampleCount << "\n"
                          << "Unique Deltas   : " << (int)lastStats.uniqueCount << "\n"
                          << "Raw Size        : " << lastStats.rawBytes << " bytes\n"
                          << "Compressed Size : " << lastStats.compressedBytes << " bytes (" << lastStats.compressedBits << " bits)\n"
                          << "Ratio           : " << lastStats.compressionRatio << "x\n";
            } else {
                const int16_t* deltas = compressor.getDeltas();
                std::cout << "\nRaw -> Delta:\n";
                for (uint8_t i = 0; i < count; ++i) std::cout << samples[i] << " -> " << deltas[i] << "\n";
            }
        }
        else if (choice == 5) {
            if (csvLen == 0 && !loadCsvFile()) { std::cout << "Could not open " << CSV_PATH << "\n"; continue; }
            runSensorPipeline();
        }
        else if (choice == 6) {
            if (lastStats.compressedBytes == 0) { std::cout << "Run compression (option 3) first!\n"; continue; }
            runRadioQueue(lastStats);
        }
        else if (choice != 0) std::cout << "Invalid choice.\n";
    }
    return 0;
}
