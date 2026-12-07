#include "nx_bus.h"
#include "nx_forward.h"
#include <ModbusClientRTU.h>
#include <atomic>
#include <mutex>
#include <queue>
#include <cstring>

namespace nx
{
    namespace
    {
        struct Block
        {
            uint16_t regs[NX_BLOCK_REGS];
            uint32_t stamp;
            bool valid;
        };

        struct Command
        {
            uint8_t fc;
            uint16_t addr;
            uint16_t value;
        };

        ModbusClientRTU rtu(-1, 50);
        Block blocks[NX_MAX_CHIPS_HW];
        std::mutex cacheMtx;
        std::mutex cmdMtx;
        std::queue<Command> commands;
        std::atomic<uint32_t> token{1};
        std::atomic<bool> isOnline{false};
        std::atomic<uint32_t> cycles{0};
        std::atomic<uint32_t> errors{0};
        std::atomic<uint8_t> nbChips{0};
        bool isAuto = true;

        // Arrondit au modèle existant le plus proche par excès (1, 2, 3 ou 6 puces)
        uint8_t roundToModel(uint8_t n)
        {
            if (n == 0) return 0;
            if (n <= 3) return n;
            return 6;
        }

        // Détection : une puce est présente si l'ARM répond sans exception sur son bloc.
        uint8_t probeChips()
        {
            uint8_t found = 0;
            for (int c = 0; c < NX_MAX_CHIPS_HW; c++)
            {
                bool ok = false;
                for (int attempt = 0; attempt < 3 && !ok; attempt++)
                {
                    ModbusMessage r = rtu.syncRequest(token++, ARM_SLAVE_ID, READ_HOLD_REGISTER,
                                                      (uint16_t)((c + 1) * 100), (uint16_t)2);
                    ok = r.getError() == SUCCESS;
                    if (r.getError() == ILLEGAL_DATA_ADDRESS)
                        break;                       // bloc inexistant : inutile d'insister
                }
                if (!ok)
                    break;
                found = c + 1;
            }
            return roundToModel(found);
        }

        inline uint16_t blockBase(int chip) { return (chip + 1) * 100; }

        inline uint32_t u32(const uint16_t* r)
        {
#if WORD_ORDER_LOW_FIRST
            return (uint32_t)r[0] | ((uint32_t)r[1] << 16);
#else
            return ((uint32_t)r[0] << 16) | (uint32_t)r[1];
#endif
        }

        inline float f32(const uint16_t* r)
        {
            uint32_t v = u32(r);
            float f;
            memcpy(&f, &v, sizeof f);
            return f;
        }

        void runCommands()
        {
            for (;;)
            {
                Command c;
                {
                    std::lock_guard<std::mutex> lk(cmdMtx);
                    if (commands.empty())
                        return;
                    c = commands.front();
                    commands.pop();
                }
                ModbusMessage r = rtu.syncRequest(token++, ARM_SLAVE_ID, c.fc, c.addr, c.value);
                if (r.getError() != SUCCESS)
                {
                    errors++;
                    Serial.printf("[NX] commande FC%02X @%u en erreur : %02X\n", c.fc, c.addr, (int)r.getError());
                }
                else
                    Serial.printf("[NX] commande FC%02X @%u OK\n", c.fc, c.addr);
            }
        }

        void pollTask(void*)
        {
            uint32_t failedCycles = 0;
            while (nbChips == 0)
            {
                uint8_t n = probeChips();
                if (n)
                {
                    nbChips = n;
                    Serial.printf("[NX] détection : %u puce(s) -> %s\n", n, modelName());
                }
                else
                {
                    Serial.println("[NX] l'ARM ne répond pas, nouvelle détection dans 5 s");
                    vTaskDelay(pdMS_TO_TICKS(5000));
                }
            }
            for (;;)
            {
                uint32_t start = millis();
                runCommands();
                const int count = nbChips;

                bool anyOk = false;
                for (int c = 0; c < count; c++)
                {
                    ModbusMessage r = rtu.syncRequest(token++, ARM_SLAVE_ID, READ_HOLD_REGISTER,
                                                      blockBase(c), (uint16_t)NX_BLOCK_REGS);
                    // Réponse attendue : [id][fc][nb octets][données…]
                    if (r.getError() == SUCCESS && r.size() >= 3 + 2 * NX_BLOCK_REGS)
                    {
                        uint16_t tmp[NX_BLOCK_REGS];
                        uint16_t idx = 3;
                        for (int i = 0; i < NX_BLOCK_REGS; i++)
                            idx = r.get(idx, tmp[i]);
                        std::lock_guard<std::mutex> lk(cacheMtx);
                        memcpy(blocks[c].regs, tmp, sizeof tmp);
                        blocks[c].stamp = millis();
                        blocks[c].valid = true;
                        anyOk = true;
                    }
                    else
                    {
                        errors++;
                    }
                }

                if (anyOk)
                {
                    failedCycles = 0;
                    cycles++;
                    isOnline = true;
                }
                else if (++failedCycles >= COMM_FAIL_CYCLES)
                {
                    isOnline = false;
                }

                uint32_t spent = millis() - start;
                vTaskDelay(pdMS_TO_TICKS(spent < POLL_INTERVAL_MS ? POLL_INTERVAL_MS - spent : 10));
            }
        }
    } // namespace

    void begin(uint8_t forcedChips)
    {
        memset(blocks, 0, sizeof blocks);
        nbChips = modelToChips(forcedChips);
        isAuto = nbChips == 0;
        if (!isAuto)
            Serial.printf("[NX] modèle imposé : %s\n", modelName());
        RTUutils::prepareHardwareSerial(Serial1);
        Serial1.begin(ARM_BAUD, SERIAL_8N1, ARM_PIN_RX, ARM_PIN_TX);
        rtu.setTimeout(ARM_TIMEOUT_MS);
        rtu.begin(Serial1, 1);
        xTaskCreatePinnedToCore(pollTask, "nxpoll", 6144, nullptr, 2, nullptr, 1);
    }

    bool readCached(uint16_t addr, uint16_t count, uint16_t* out, uint32_t maxAgeMs)
    {
        if (addr < 100)
            return false;
        int chip = addr / 100 - 1;
        if (chip < 0 || chip >= nbChips)
            return false;
        uint16_t off = addr - blockBase(chip);
        if (off + count > NX_BLOCK_REGS)
            return false;
        std::lock_guard<std::mutex> lk(cacheMtx);
        const Block& b = blocks[chip];
        if (!b.valid || millis() - b.stamp > maxAgeMs)
            return false;
        memcpy(out, &b.regs[off], count * sizeof(uint16_t));
        return true;
    }

    ModbusMessage forward(ModbusMessage request)
    {
        request.setServerID(ARM_SLAVE_ID);
        return rtu.syncRequest(request, token++);
    }

    void writeCoil(uint16_t addr, bool on)
    {
        std::lock_guard<std::mutex> lk(cmdMtx);
        commands.push({WRITE_COIL, addr, (uint16_t)(on ? 0xFF00 : 0x0000)});
    }

    void writeRegister(uint16_t addr, uint16_t value)
    {
        std::lock_guard<std::mutex> lk(cmdMtx);
        commands.push({WRITE_HOLD_REGISTER, addr, value});
    }

    void snapshot(Snapshot& s, bool energyAsFloat)
    {
        Block copy[NX_MAX_CHIPS_HW];
        {
            std::lock_guard<std::mutex> lk(cacheMtx);
            memcpy(copy, blocks, sizeof copy);
        }
        uint32_t newest = 0;
        for (int c = 0; c < NX_MAX_CHIPS_HW; c++)
        {
            const uint16_t* r = copy[c].regs;
            s.chipValid[c] = c < nbChips && copy[c].valid && (millis() - copy[c].stamp) < CACHE_MAX_AGE_MS;
            if (!copy[c].valid || c >= nbChips)
                continue;
            if (copy[c].stamp > newest)
                newest = copy[c].stamp;
            for (int i = 0; i < 10; i++)
            {
                int n = c * 10 + i;
                s.current[n] = u32(&r[2 * i]) * 0.001f;
                s.power[n] = (int32_t)u32(&r[20 + 2 * i]) * 0.1f;
                s.energy[n] = energyAsFloat ? (double)f32(&r[40 + 2 * i]) : (double)u32(&r[40 + 2 * i]);
            }
            s.energySum[c] = energyAsFloat ? (double)f32(&r[60]) : (double)u32(&r[60]);
            s.voltage[c] = r[62] * 0.01f;
            s.frequency[c] = r[63] * 0.01f;
            s.temperature[c] = f32(&r[64]);
            s.powerFactor[c] = f32(&r[66]);
        }
        s.stamp = newest;
    }

    uint8_t chipCount() { return nbChips; }
    bool chipCountAuto() { return isAuto; }
    uint8_t modelToChips(uint8_t m) { return (m == 1 || m == 2 || m == 3 || m == 6) ? m : 0; }

    const char* modelName()
    {
        switch (nbChips.load())
        {
        case 1: return "N10";
        case 2: return "N20";
        case 3: return "N30";
        case 6: return "N60";
        default: return "?";
        }
    }

    bool online() { return isOnline; }
    uint32_t okCycles() { return cycles; }
    uint32_t errorCount() { return errors; }
}
