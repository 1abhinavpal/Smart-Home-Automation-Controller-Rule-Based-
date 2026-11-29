#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NAME_SIZE 50
#define TYPE_SIZE 20

typedef struct Schedule {
    int startHour;
    int endHour;
    int enabled;
    struct Schedule *next;
} Schedule;

typedef struct {
    int id;
    char name[NAME_SIZE];
    char type[TYPE_SIZE];
    int status;                 // 0 = OFF, 1 = ON
    double power_rating;        // Power in watts
    double energy_kwh;
    int manual_override;        // 1 = automation disabled
    Schedule *schedules;
} Device;

typedef struct {
    double temperature;
    int ambient_light;          // 0 to 100
    int occupancy;              // 0 = empty, 1 = occupied
    int currentHour;            // 0 to 23
} Sensors;

typedef struct Rule Rule;
typedef void (*ActionFunction)(Device *);

struct Rule {
    int conditionCode;
    char description[100];
    ActionFunction action;
};

Device *devices = NULL;
int deviceCount = 0;
int nextID = 1;
double thermostat = 26.0;

/* ---------- Device actions ---------- */

void turnOn(Device *d) {
    d->status = 1;
}

void turnOff(Device *d) {
    d->status = 0;
}

int findDevice(int id) {
    for (int i = 0; i < deviceCount; i++) {
        if (devices[i].id == id)
            return i;
    }
    return -1;
}

/* ---------- Dynamic device storage ---------- */

void addDevice(void) {
    Device *temp = realloc(
        devices, (deviceCount + 1) * sizeof(Device)
    );

    if (temp == NULL) {
        printf("Memory allocation failed.\n");
        return;
    }

    devices = temp;
    Device *d = &devices[deviceCount];

    d->id = nextID++;
    printf("Enter device name: ");
    scanf(" %49[^\n]", d->name);

    printf("Enter type (AC/Light/Fan/Other): ");
    scanf(" %19s", d->type);

    printf("Enter power rating in watts: ");
    scanf("%lf", &d->power_rating);

    if (d->power_rating < 0) {
        printf("Invalid power rating.\n");
        return;
    }

    d->status = 0;
    d->energy_kwh = 0.0;
    d->manual_override = 0;
    d->schedules = NULL;

    deviceCount++;
    printf("Device added successfully. ID = %d\n", d->id);
}

void listDevices(void) {
    if (deviceCount == 0) {
        printf("No devices available.\n");
        return;
    }

    printf("\n--- SMART HOME DEVICES ---\n");

    for (int i = 0; i < deviceCount; i++) {
        Device *d = &devices[i];

        printf("ID: %d | Name: %s | Type: %s | "
               "Status: %s | Power: %.1f W | "
               "Energy: %.4f kWh | Override: %s\n",
               d->id, d->name, d->type,
               d->status ? "ON" : "OFF",
               d->power_rating, d->energy_kwh,
               d->manual_override ? "YES" : "NO");
    }
}

/* ---------- Dynamic schedules ---------- */

void addSchedule(void) {
    int id, start, end;
    printf("Enter device ID: ");
    scanf("%d", &id);

    int index = findDevice(id);
    if (index == -1) {
        printf("Device not found.\n");
        return;
    }

    printf("Enter start hour (0-23): ");
    scanf("%d", &start);
    printf("Enter end hour (1-24): ");
    scanf("%d", &end);

    if (start < 0 || start > 23 ||
        end < 1 || end > 24 || start >= end) {
        printf("Invalid schedule. Use start < end.\n");
        return;
    }

    Schedule *s = malloc(sizeof(Schedule));
    if (s == NULL) {
        printf("Schedule allocation failed.\n");
        return;
    }

    s->startHour = start;
    s->endHour = end;
    s->enabled = 1;
    s->next = devices[index].schedules;
    devices[index].schedules = s;

    printf("Schedule added successfully.\n");
}

int scheduleActive(const Device *d, int hour) {
    for (Schedule *s = d->schedules; s != NULL; s = s->next) {
        if (s->enabled &&
            hour >= s->startHour && hour < s->endHour)
            return 1;
    }
    return 0;
}

/* ---------- Rule engine ---------- */

int evaluateCondition(int code, const Device *d,
                      const Sensors *s, double setPoint) {
    switch (code) {
        case 1:
            return strcmp(d->type, "AC") == 0 &&
                   s->temperature > setPoint &&
                   s->occupancy;

        case 2:
            return strcmp(d->type, "AC") == 0 &&
                   (!s->occupancy ||
                    s->temperature <= setPoint);

        case 3:
            return strcmp(d->type, "Light") == 0 &&
                   s->ambient_light < 30 &&
                   s->occupancy;

        case 4:
            return strcmp(d->type, "Light") == 0 &&
                   (!s->occupancy ||
                    s->ambient_light >= 30);

        case 5:
            return strcmp(d->type, "Fan") == 0 &&
                   s->temperature > setPoint &&
                   s->occupancy;

        case 6:
            return strcmp(d->type, "Fan") == 0 &&
                   (!s->occupancy ||
                    s->temperature <= setPoint);

        default:
            return 0;
    }
}

void evaluateRules(const Sensors *s, double setPoint) {
    Rule rules[] = {
        {1, "AC ON: hot and occupied", turnOn},
        {2, "AC OFF: cool or unoccupied", turnOff},
        {3, "Light ON: dark and occupied", turnOn},
        {4, "Light OFF: bright or unoccupied", turnOff},
        {5, "Fan ON: hot and occupied", turnOn},
        {6, "Fan OFF: cool or unoccupied", turnOff}
    };

    int ruleCount = sizeof(rules) / sizeof(rules[0]);

    for (int i = 0; i < deviceCount; i++) {
        Device *d = &devices[i];

        /* Manual override has highest priority. */
        if (d->manual_override)
            continue;

        /* Active schedule has priority over sensor rules. */
        int scheduled = scheduleActive(d, s->currentHour);
        if (d->schedules != NULL) {
            if (scheduled)
                turnOn(d);
            else
                turnOff(d);
            continue;
        }

        for (int r = 0; r < ruleCount; r++) {
            if (evaluateCondition(rules[r].conditionCode,
                                  d, s, setPoint)) {
                rules[r].action(d);
                printf("%s -> %s\n",
                       d->name, rules[r].description);
                break;
            }
        }
    }
}

/* ---------- Sensors and energy ---------- */

void readSensors(Sensors *s) {
    printf("Enter temperature (C): ");
    scanf("%lf", &s->temperature);

    printf("Enter ambient light (0-100): ");
    scanf("%d", &s->ambient_light);

    printf("Is anyone home? (1=Yes, 0=No): ");
    scanf("%d", &s->occupancy);

    printf("Enter current hour (0-23): ");
    scanf("%d", &s->currentHour);

    if (s->ambient_light < 0 || s->ambient_light > 100 ||
        (s->occupancy != 0 && s->occupancy != 1) ||
        s->currentHour < 0 || s->currentHour > 23) {
        printf("Invalid sensor input. Try again.\n");
        readSensors(s);
    }
}

void updateEnergy(void) {
    /* One evaluation cycle represents one simulated hour. */
    for (int i = 0; i < deviceCount; i++) {
        if (devices[i].status)
            devices[i].energy_kwh +=
                devices[i].power_rating / 1000.0;
    }
}

void energyReport(void) {
    double total = 0.0;

    printf("\n--- ENERGY REPORT ---\n");

    for (int i = 0; i < deviceCount; i++) {
        printf("%s: %.4f kWh\n",
               devices[i].name, devices[i].energy_kwh);
        total += devices[i].energy_kwh;
    }

    printf("Total energy consumption: %.4f kWh\n", total);
}

/* ---------- Manual override and what-if ---------- */

void manualControl(void) {
    int id, status, override;

    printf("Enter device ID: ");
    scanf("%d", &id);

    int index = findDevice(id);
    if (index == -1) {
        printf("Device not found.\n");
        return;
    }

    printf("Enter status (1=ON, 0=OFF): ");
    scanf("%d", &status);

    if (status != 0 && status != 1) {
        printf("Invalid status.\n");
        return;
    }

    printf("Enable manual override? (1=Yes, 0=No): ");
    scanf("%d", &override);

    if (override != 0 && override != 1) {
        printf("Invalid override value.\n");
        return;
    }

    devices[index].status = status;
    devices[index].manual_override = override;

    printf("Device status updated.\n");
}

void whatIfScenario(const Sensors *s) {
    double change;

    printf("Enter thermostat change in C (e.g. 2 or -2): ");
    scanf("%lf", &change);

    double newSetPoint = thermostat + change;

    printf("\nCurrent thermostat: %.1f C\n", thermostat);
    printf("Simulated thermostat: %.1f C\n", newSetPoint);

    printf("Predicted device states (without changing actual states):\n");

    for (int i = 0; i < deviceCount; i++) {
        Device *d = &devices[i];
        int predicted = d->status;

        if (!d->manual_override) {
            if (d->schedules != NULL) {
                predicted = scheduleActive(d, s->currentHour);
            } else if (strcmp(d->type, "AC") == 0) {
                predicted = s->occupancy &&
                            s->temperature > newSetPoint;
            } else if (strcmp(d->type, "Light") == 0) {
                predicted = s->occupancy &&
                            s->ambient_light < 30;
            } else if (strcmp(d->type, "Fan") == 0) {
                predicted = s->occupancy &&
                            s->temperature > newSetPoint;
            }
        }

        printf("%s: %s\n", d->name,
               predicted ? "ON" : "OFF");
    }
}

void changeThermostat(void) {
    printf("Current thermostat: %.1f C\n", thermostat);
    printf("Enter new thermostat temperature: ");
    scanf("%lf", &thermostat);
}

/* ---------- Optional file persistence ---------- */

void saveConfiguration(void) {
    FILE *fp = fopen("smart_home.txt", "w");

    if (fp == NULL) {
        printf("Could not open configuration file.\n");
        return;
    }

    fprintf(fp, "%.2f\n%d\n", thermostat, deviceCount);

    for (int i = 0; i < deviceCount; i++) {
        Device *d = &devices[i];

        fprintf(fp, "%d\n%s\n%s\n%.2f\n%d\n%d\n",
                d->id, d->name, d->type,
                d->power_rating, d->status,
                d->manual_override);

        int count = 0;
        for (Schedule *s = d->schedules;
             s != NULL; s = s->next)
            count++;

        fprintf(fp, "%d\n", count);

        for (Schedule *s = d->schedules;
             s != NULL; s = s->next) {
            fprintf(fp, "%d %d %d\n",
                    s->startHour, s->endHour, s->enabled);
        }
    }

    fclose(fp);
    printf("Configuration saved to smart_home.txt\n");
}

void loadConfiguration(void) {
    FILE *fp = fopen("smart_home.txt", "r");

    if (fp == NULL) {
        printf("No saved configuration found.\n");
        return;
    }

    double savedThermostat;
    int count;

    if (fscanf(fp, "%lf%d", &savedThermostat, &count) != 2 ||
        count < 0 || count > 1000) {
        printf("Invalid configuration file.\n");
        fclose(fp);
        return;
    }

    Device *loaded = calloc((size_t)count, sizeof(Device));
    if (count > 0 && loaded == NULL) {
        printf("Memory allocation failed.\n");
        fclose(fp);
        return;
    }

    int loadedCount = 0;
    int maxID = 0;

    for (int i = 0; i < count; i++) {
        Device *d = &loaded[i];
        int scheduleCount;

        if (fscanf(fp, "%d\n%49[^\n]\n%19s\n%lf%d%d%d",
                   &d->id, d->name, d->type,
                   &d->power_rating, &d->status,
                   &d->manual_override, &scheduleCount) != 7 ||
            d->power_rating < 0 || scheduleCount < 0 ||
            scheduleCount > 1000) {
            printf("Invalid device data in file.\n");
            goto load_error;
        }

        d->energy_kwh = 0.0;
        d->schedules = NULL;

        for (int j = 0; j < scheduleCount; j++) {
            Schedule *s = malloc(sizeof(Schedule));
            if (s == NULL)
                goto load_error;

            if (fscanf(fp, "%d%d%d", &s->startHour,
                       &s->endHour, &s->enabled) != 3 ||
                s->startHour < 0 || s->startHour > 23 ||
                s->endHour < 1 || s->endHour > 24 ||
                s->startHour >= s->endHour ||
                (s->enabled != 0 && s->enabled != 1)) {
                free(s);
                goto load_error;
            }

            s->next = d->schedules;
            d->schedules = s;
        }

        if (d->id > maxID)
            maxID = d->id;

        loadedCount++;
    }

    fclose(fp);

    for (int i = 0; i < deviceCount; i++) {
        Schedule *s = devices[i].schedules;
        while (s != NULL) {
            Schedule *next = s->next;
            free(s);
            s = next;
        }
    }
    free(devices);

    devices = loaded;
    deviceCount = count;
    nextID = maxID + 1;
    thermostat = savedThermostat;

    printf("Configuration loaded successfully.\n");
    return;

load_error:
    for (int i = 0; i < count; i++) {
        Schedule *s = loaded[i].schedules;
        while (s != NULL) {
            Schedule *next = s->next;
            free(s);
            s = next;
        }
    }
    free(loaded);
    fclose(fp);
    printf("Configuration file could not be loaded.\n");
}

void freeAll(void) {
    for (int i = 0; i < deviceCount; i++) {
        Schedule *s = devices[i].schedules;

        while (s != NULL) {
            Schedule *next = s->next;
            free(s);
            s = next;
        }
    }

    free(devices);
}

/* ---------- Main program ---------- */

int main(void) {
    int choice;
    Sensors sensors = {25.0, 50, 1, 12};

    do {
        printf("\n===== SMART HOME CONTROLLER =====\n");
        printf("1. Add device\n");
        printf("2. List devices\n");
        printf("3. Configure schedule\n");
        printf("4. Read sensors and evaluate rules\n");
        printf("5. Manual device control\n");
        printf("6. Energy report\n");
        printf("7. What-if thermostat scenario\n");
        printf("8. Change thermostat\n");
        printf("9. Save configuration\n");
        printf("10. Load configuration\n");
        printf("0. Exit\n");
        printf("Enter choice: ");

        if (scanf("%d", &choice) != 1) {
            printf("Invalid input. Restart the program.\n");
            break;
        }

        switch (choice) {
            case 1:
                addDevice();
                break;

            case 2:
                listDevices();
                break;

            case 3:
                addSchedule();
                break;

            case 4:
                readSensors(&sensors);
                evaluateRules(&sensors, thermostat);
                updateEnergy();
                printf("Automation cycle completed "
                       "(1 simulated hour).\n");
                break;

            case 5:
                manualControl();
                break;

            case 6:
                energyReport();
                break;

            case 7:
                whatIfScenario(&sensors);
                break;

            case 8:
                changeThermostat();
                break;

            case 9:
                saveConfiguration();
                break;

            case 10:
                loadConfiguration();
                break;

            case 0:
                printf("Exiting Smart Home Controller.\n");
                break;

            default:
                printf("Invalid choice. Try again.\n");
        }
    } while (choice != 0);

    freeAll();
    return 0;
}
