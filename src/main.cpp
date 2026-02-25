#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <functional>
#include <stdexcept>
#include <string>
#include <unordered_set>

#include <sqlite3.h>

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

static QString resolveDatabasePath() {
    QString appDataDir = QDir::homePath() + "/Library/Application Support/Civilization";
    if (!QDir().mkpath(appDataDir)) {
        appDataDir = QDir::currentPath();
        QDir().mkpath(appDataDir);
    }

    const QString dbPath = appDataDir + "/civilization.db";
    if (!QFileInfo::exists(dbPath)) {
        const QString seedPath = QCoreApplication::applicationDirPath() + "/../Resources/civilization_seed.db";
        if (QFileInfo::exists(seedPath)) {
            QFile::copy(seedPath, dbPath);
        }
    }
    return dbPath;
}

struct GameState {
    double gold = 0.0;
    double food = 0.0;
    double science = 0.0;
    double wood = 0.0;
    double stone = 0.0;
    double culture = 0.0;

    double population = 0.0;
    int farmers = 0;
    int craftsmen = 0;
    int researchers = 0;
    int administrators = 0;

    int farmLevel = 0;
    int workshopLevel = 0;
    int academyLevel = 0;
    int marketLevel = 0;
    int housingLevel = 0;
    int universityLevel = 0;
    int granaryLevel = 0;
    int lumberyardLevel = 0;
    int quarryLevel = 0;
    int theaterLevel = 0;

    int agricultureTech = 0;
    int industryTech = 0;
    int governanceTech = 0;
    int educationTech = 0;
    int commerceTech = 0;
    int sanitationTech = 0;
    int urbanPlanningTech = 0;
    int civilServiceTech = 0;
    int cultureTech = 0;

    int policy = 0;
    double starvationSeconds = 0.0;
    std::int64_t lastSavedAt = 0;
};

struct Rates {
    double goldPerSec = 0.0;
    double foodPerSec = 0.0;
    double sciencePerSec = 0.0;
    double woodPerSec = 0.0;
    double stonePerSec = 0.0;
    double culturePerSec = 0.0;
    double populationPerSec = 0.0;
};

class Database {
public:
    explicit Database(const std::string& dbPath) {
        if (sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK) {
            std::string message = sqlite3_errmsg(db_);
            sqlite3_close(db_);
            db_ = nullptr;
            throw std::runtime_error("Failed to open database: " + message);
        }

        exec("PRAGMA journal_mode=WAL;");
        exec("CREATE TABLE IF NOT EXISTS save_slot ("
             "id INTEGER PRIMARY KEY CHECK(id=1),"
             "gold REAL NOT NULL,"
             "food REAL NOT NULL,"
             "science REAL NOT NULL,"
             "wood REAL NOT NULL DEFAULT 0,"
             "stone REAL NOT NULL DEFAULT 0,"
             "culture REAL NOT NULL DEFAULT 0,"
             "population REAL NOT NULL DEFAULT 0,"
             "farmers INTEGER NOT NULL DEFAULT 0,"
             "craftsmen INTEGER NOT NULL DEFAULT 0,"
             "researchers INTEGER NOT NULL DEFAULT 0,"
             "administrators INTEGER NOT NULL DEFAULT 0,"
             "farm_level INTEGER NOT NULL,"
             "workshop_level INTEGER NOT NULL,"
             "academy_level INTEGER NOT NULL,"
             "market_level INTEGER NOT NULL DEFAULT 0,"
             "housing_level INTEGER NOT NULL DEFAULT 0,"
             "university_level INTEGER NOT NULL DEFAULT 0,"
             "granary_level INTEGER NOT NULL DEFAULT 0,"
             "lumberyard_level INTEGER NOT NULL DEFAULT 0,"
             "quarry_level INTEGER NOT NULL DEFAULT 0,"
             "theater_level INTEGER NOT NULL DEFAULT 0,"
             "agriculture_tech INTEGER NOT NULL,"
             "industry_tech INTEGER NOT NULL,"
             "governance_tech INTEGER NOT NULL,"
             "education_tech INTEGER NOT NULL DEFAULT 0,"
             "commerce_tech INTEGER NOT NULL DEFAULT 0,"
             "sanitation_tech INTEGER NOT NULL DEFAULT 0,"
             "urban_planning_tech INTEGER NOT NULL DEFAULT 0,"
             "civil_service_tech INTEGER NOT NULL DEFAULT 0,"
             "culture_tech INTEGER NOT NULL DEFAULT 0,"
             "starvation_seconds REAL NOT NULL DEFAULT 0,"
             "policy INTEGER NOT NULL,"
             "last_saved_at INTEGER NOT NULL"
             ");");
        migrateLegacySchema();
        seedIfEmpty();
    }

    ~Database() {
        if (db_ != nullptr) {
            sqlite3_close(db_);
        }
    }

    bool load(GameState& state) {
        const char* sql =
            "SELECT gold, food, science, wood, stone, culture, population, "
            "farmers, craftsmen, researchers, administrators, "
            "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, "
            "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, "
            "starvation_seconds, policy, last_saved_at "
            "FROM save_slot WHERE id=1;";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare load query.");
        }

        const int rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) {
            state.gold = sqlite3_column_double(stmt, 0);
            state.food = sqlite3_column_double(stmt, 1);
            state.science = sqlite3_column_double(stmt, 2);
            state.wood = sqlite3_column_double(stmt, 3);
            state.stone = sqlite3_column_double(stmt, 4);
            state.culture = sqlite3_column_double(stmt, 5);
            state.population = sqlite3_column_double(stmt, 6);
            state.farmers = sqlite3_column_int(stmt, 7);
            state.craftsmen = sqlite3_column_int(stmt, 8);
            state.researchers = sqlite3_column_int(stmt, 9);
            state.administrators = sqlite3_column_int(stmt, 10);
            state.farmLevel = sqlite3_column_int(stmt, 11);
            state.workshopLevel = sqlite3_column_int(stmt, 12);
            state.academyLevel = sqlite3_column_int(stmt, 13);
            state.marketLevel = sqlite3_column_int(stmt, 14);
            state.housingLevel = sqlite3_column_int(stmt, 15);
            state.universityLevel = sqlite3_column_int(stmt, 16);
            state.granaryLevel = sqlite3_column_int(stmt, 17);
            state.lumberyardLevel = sqlite3_column_int(stmt, 18);
            state.quarryLevel = sqlite3_column_int(stmt, 19);
            state.theaterLevel = sqlite3_column_int(stmt, 20);
            state.agricultureTech = sqlite3_column_int(stmt, 21);
            state.industryTech = sqlite3_column_int(stmt, 22);
            state.governanceTech = sqlite3_column_int(stmt, 23);
            state.educationTech = sqlite3_column_int(stmt, 24);
            state.commerceTech = sqlite3_column_int(stmt, 25);
            state.sanitationTech = sqlite3_column_int(stmt, 26);
            state.urbanPlanningTech = sqlite3_column_int(stmt, 27);
            state.civilServiceTech = sqlite3_column_int(stmt, 28);
            state.cultureTech = sqlite3_column_int(stmt, 29);
            state.starvationSeconds = sqlite3_column_double(stmt, 30);
            state.policy = sqlite3_column_int(stmt, 31);
            state.lastSavedAt = sqlite3_column_int64(stmt, 32);
            sqlite3_finalize(stmt);
            return true;
        }

        sqlite3_finalize(stmt);
        return false;
    }

    void save(const GameState& state) {
        const char* sql =
            "INSERT INTO save_slot("
            "id, gold, food, science, wood, stone, culture, population, "
            "farmers, craftsmen, researchers, administrators, "
            "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, "
            "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, "
            "starvation_seconds, policy, last_saved_at"
            ") VALUES ("
            "1, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?"
            ") ON CONFLICT(id) DO UPDATE SET "
            "gold=excluded.gold, food=excluded.food, science=excluded.science, wood=excluded.wood, stone=excluded.stone, culture=excluded.culture, population=excluded.population, "
            "farmers=excluded.farmers, craftsmen=excluded.craftsmen, researchers=excluded.researchers, administrators=excluded.administrators, "
            "farm_level=excluded.farm_level, workshop_level=excluded.workshop_level, academy_level=excluded.academy_level, "
            "market_level=excluded.market_level, housing_level=excluded.housing_level, university_level=excluded.university_level, granary_level=excluded.granary_level, lumberyard_level=excluded.lumberyard_level, quarry_level=excluded.quarry_level, theater_level=excluded.theater_level, "
            "agriculture_tech=excluded.agriculture_tech, industry_tech=excluded.industry_tech, governance_tech=excluded.governance_tech, "
            "education_tech=excluded.education_tech, commerce_tech=excluded.commerce_tech, sanitation_tech=excluded.sanitation_tech, urban_planning_tech=excluded.urban_planning_tech, civil_service_tech=excluded.civil_service_tech, culture_tech=excluded.culture_tech, "
            "starvation_seconds=excluded.starvation_seconds, "
            "policy=excluded.policy, last_saved_at=excluded.last_saved_at;";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare save query.");
        }

        sqlite3_bind_double(stmt, 1, state.gold);
        sqlite3_bind_double(stmt, 2, state.food);
        sqlite3_bind_double(stmt, 3, state.science);
        sqlite3_bind_double(stmt, 4, state.wood);
        sqlite3_bind_double(stmt, 5, state.stone);
        sqlite3_bind_double(stmt, 6, state.culture);
        sqlite3_bind_double(stmt, 7, state.population);
        sqlite3_bind_int(stmt, 8, state.farmers);
        sqlite3_bind_int(stmt, 9, state.craftsmen);
        sqlite3_bind_int(stmt, 10, state.researchers);
        sqlite3_bind_int(stmt, 11, state.administrators);
        sqlite3_bind_int(stmt, 12, state.farmLevel);
        sqlite3_bind_int(stmt, 13, state.workshopLevel);
        sqlite3_bind_int(stmt, 14, state.academyLevel);
        sqlite3_bind_int(stmt, 15, state.marketLevel);
        sqlite3_bind_int(stmt, 16, state.housingLevel);
        sqlite3_bind_int(stmt, 17, state.universityLevel);
        sqlite3_bind_int(stmt, 18, state.granaryLevel);
        sqlite3_bind_int(stmt, 19, state.lumberyardLevel);
        sqlite3_bind_int(stmt, 20, state.quarryLevel);
        sqlite3_bind_int(stmt, 21, state.theaterLevel);
        sqlite3_bind_int(stmt, 22, state.agricultureTech);
        sqlite3_bind_int(stmt, 23, state.industryTech);
        sqlite3_bind_int(stmt, 24, state.governanceTech);
        sqlite3_bind_int(stmt, 25, state.educationTech);
        sqlite3_bind_int(stmt, 26, state.commerceTech);
        sqlite3_bind_int(stmt, 27, state.sanitationTech);
        sqlite3_bind_int(stmt, 28, state.urbanPlanningTech);
        sqlite3_bind_int(stmt, 29, state.civilServiceTech);
        sqlite3_bind_int(stmt, 30, state.cultureTech);
        sqlite3_bind_double(stmt, 31, state.starvationSeconds);
        sqlite3_bind_int(stmt, 32, state.policy);
        sqlite3_bind_int64(stmt, 33, state.lastSavedAt);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to execute save query.");
        }
        sqlite3_finalize(stmt);
    }

private:
    sqlite3* db_ = nullptr;

    void exec(const std::string& sql) {
        char* errorMessage = nullptr;
        const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errorMessage);
        if (rc != SQLITE_OK) {
            std::string message = errorMessage != nullptr ? errorMessage : "unknown error";
            sqlite3_free(errorMessage);
            throw std::runtime_error("SQLite exec failed: " + message);
        }
    }

    std::unordered_set<std::string> getColumns() {
        std::unordered_set<std::string> columns;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "PRAGMA table_info(save_slot);", -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to inspect save schema.");
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* text = sqlite3_column_text(stmt, 1);
            if (text != nullptr) {
                columns.insert(reinterpret_cast<const char*>(text));
            }
        }
        sqlite3_finalize(stmt);
        return columns;
    }

    void migrateLegacySchema() {
        const auto columns = getColumns();
        auto ensureColumn = [&](const std::string& name, const std::string& typeAndDefault) {
            if (columns.find(name) == columns.end()) {
                exec("ALTER TABLE save_slot ADD COLUMN " + name + " " + typeAndDefault + ";");
            }
        };

        ensureColumn("population", "REAL NOT NULL DEFAULT 0");
        ensureColumn("wood", "REAL NOT NULL DEFAULT 0");
        ensureColumn("stone", "REAL NOT NULL DEFAULT 0");
        ensureColumn("culture", "REAL NOT NULL DEFAULT 0");
        ensureColumn("farmers", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("craftsmen", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("researchers", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("administrators", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("market_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("housing_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("university_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("granary_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("lumberyard_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("quarry_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("theater_level", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("education_tech", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("commerce_tech", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("sanitation_tech", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("urban_planning_tech", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("civil_service_tech", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("culture_tech", "INTEGER NOT NULL DEFAULT 0");
        ensureColumn("starvation_seconds", "REAL NOT NULL DEFAULT 0");
    }

    void seedIfEmpty() {
        exec("INSERT OR IGNORE INTO save_slot("
             "id, gold, food, science, wood, stone, culture, population, "
             "farmers, craftsmen, researchers, administrators, "
             "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, "
             "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, "
             "starvation_seconds, policy, last_saved_at"
             ") VALUES ("
             "1, 0, 0, 0, 0, 0, 0, 0, "
             "0, 0, 0, 0, "
             "0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "
             "0, 0, 0, 0, 0, 0, 0, 0, 0, "
             "0, 0, CAST(strftime('%s','now') AS INTEGER)"
             ");");
    }
};

static std::int64_t nowEpochSec() { return static_cast<std::int64_t>(std::time(nullptr)); }

static int employedCount(const GameState& s) { return s.farmers + s.craftsmen + s.researchers + s.administrators; }
static int housingCapacity(const GameState& s) {
    int cap = s.housingLevel * 20 + s.granaryLevel * 5;
    if (s.urbanPlanningTech > 0) cap += 60;
    return cap;
}

static int availableWorkers(const GameState& s) {
    return std::max(0, static_cast<int>(std::floor(s.population)) - employedCount(s));
}

static void normalizeJobs(GameState& s) {
    s.farmers = std::max(0, s.farmers);
    s.craftsmen = std::max(0, s.craftsmen);
    s.researchers = std::max(0, s.researchers);
    s.administrators = std::max(0, s.administrators);

    int workers = static_cast<int>(std::floor(s.population));
    while (employedCount(s) > workers) {
        if (s.administrators > 0) s.administrators--;
        else if (s.researchers > 0) s.researchers--;
        else if (s.craftsmen > 0) s.craftsmen--;
        else if (s.farmers > 0) s.farmers--;
    }
}

static std::string policyName(int p) {
    if (p == 1) return "民生优先";
    if (p == 2) return "学术优先";
    if (p == 3) return "贸易优先";
    return "平衡发展";
}

static bool canResearchCrafts(const GameState& s) { return s.agricultureTech > 0; }
static bool canResearchMasonry(const GameState& s) { return s.industryTech > 0; }
static bool canResearchEducation(const GameState& s) { return s.agricultureTech > 0; }
static bool canResearchCommerce(const GameState& s) { return s.industryTech > 0; }
static bool canResearchUrbanPlanning(const GameState& s) { return s.governanceTech > 0 && s.educationTech > 0; }
static bool canResearchCivilService(const GameState& s) { return s.urbanPlanningTech > 0 && s.commerceTech > 0; }
static bool canResearchCulture(const GameState& s) { return s.educationTech > 0; }
static bool canResearchPublicHealth(const GameState& s) { return s.civilServiceTech > 0 && s.cultureTech > 0; }

static bool unlockedFarm(const GameState& s) { return s.agricultureTech > 0; }
static bool unlockedWorkshop(const GameState& s) { return s.industryTech > 0; }
static bool unlockedAcademy(const GameState& s) { return s.educationTech > 0; }
static bool unlockedGranary(const GameState& s) { return s.agricultureTech > 0; }
static bool unlockedLumberyard(const GameState& s) { return s.industryTech > 0; }
static bool unlockedQuarry(const GameState& s) { return s.governanceTech > 0; }
static bool unlockedMarket(const GameState& s) { return s.commerceTech > 0; }
static bool unlockedUniversity(const GameState& s) { return s.urbanPlanningTech > 0; }
static bool unlockedTheater(const GameState& s) { return s.cultureTech > 0; }

static int totalTechDone(const GameState& s) {
    return s.agricultureTech + s.industryTech + s.governanceTech + s.educationTech + s.commerceTech +
           s.sanitationTech + s.urbanPlanningTech + s.civilServiceTech + s.cultureTech;
}

static double techInflation(const GameState& s) {
    return std::pow(1.32, totalTechDone(s));
}

static Rates calculateRates(const GameState& s) {
    Rates r;
    const double foodProd = s.farmLevel * 1.7 + s.granaryLevel * 0.9 + s.farmers * 0.92;
    const double goldProd = s.workshopLevel * 1.6 + s.marketLevel * 2.2 + s.craftsmen * 1.02 + s.administrators * 0.45;
    const double sciProd = s.academyLevel * 1.15 + s.universityLevel * 2.5 + s.researchers * 1.28 + s.administrators * 0.22;
    const double woodProd = s.lumberyardLevel * 1.5 + s.craftsmen * 0.35;
    const double stoneProd = s.quarryLevel * 1.3 + s.craftsmen * 0.22;
    const double cultureProd = s.theaterLevel * 1.5 + s.administrators * 0.40 + s.researchers * 0.10;

    const double foodCostPerPop = 0.28 - (s.sanitationTech > 0 ? 0.04 : 0.0);
    const double foodConsumption = s.population * foodCostPerPop;

    r.foodPerSec = foodProd - foodConsumption;
    r.goldPerSec = goldProd;
    r.sciencePerSec = sciProd;
    r.woodPerSec = woodProd;
    r.stonePerSec = stoneProd;
    r.culturePerSec = cultureProd;

    if (s.agricultureTech > 0) r.foodPerSec *= 1.15;
    if (s.industryTech > 0) {
        r.goldPerSec *= 1.10;
        r.woodPerSec *= 1.15;
    }
    if (s.governanceTech > 0) r.stonePerSec *= 1.20;
    if (s.educationTech > 0) r.sciencePerSec *= 1.15;
    if (s.commerceTech > 0) {
        r.goldPerSec *= 1.15;
        r.culturePerSec *= 1.10;
    }
    if (s.urbanPlanningTech > 0) {
        r.foodPerSec *= 1.10;
        r.goldPerSec *= 1.10;
        r.sciencePerSec *= 1.10;
    }
    if (s.civilServiceTech > 0) {
        r.culturePerSec *= 1.20;
        r.goldPerSec *= 1.08;
    }
    if (s.cultureTech > 0) {
        r.culturePerSec *= 1.30;
        r.sciencePerSec *= 1.10;
    }

    const double govBonus = 1.0 + 0.02 * s.administrators;
    r.foodPerSec *= govBonus;
    r.goldPerSec *= govBonus;
    r.sciencePerSec *= govBonus;
    r.woodPerSec *= govBonus;
    r.stonePerSec *= govBonus;
    r.culturePerSec *= govBonus;

    if (s.policy == 1) {
        r.foodPerSec *= 1.25;
        r.goldPerSec *= 0.94;
    } else if (s.policy == 2) {
        r.sciencePerSec *= 1.30;
        r.foodPerSec *= 0.95;
    } else if (s.policy == 3) {
        r.goldPerSec *= 1.22;
        r.foodPerSec *= 0.95;
        r.sciencePerSec *= 0.95;
    }

    const double freeHousing = static_cast<double>(housingCapacity(s)) - s.population;
    if (freeHousing > 0.0 && s.food > 10.0) {
        double growthBase = 0.0015 + 0.0003 * s.administrators;
        if (s.sanitationTech > 0) growthBase += 0.0015;
        if (s.population < 1.0) growthBase += 0.0040;
        const double foodSupport = 1.0 + std::min(1.0, std::max(0.0, r.foodPerSec) / 40.0);
        r.populationPerSec = growthBase * foodSupport * std::min(1.0, freeHousing / 35.0);
    } else if (r.foodPerSec < 0.0 && s.population > 0.0) {
        r.populationPerSec = -0.004 - std::min(0.08, (-r.foodPerSec) / 140.0);
    }
    return r;
}

static void clampState(GameState& s) {
    s.gold = std::max(0.0, s.gold);
    s.food = std::max(0.0, s.food);
    s.science = std::max(0.0, s.science);
    s.wood = std::max(0.0, s.wood);
    s.stone = std::max(0.0, s.stone);
    s.culture = std::max(0.0, s.culture);
    s.starvationSeconds = std::clamp(s.starvationSeconds, 0.0, 60.0);
    s.population = std::clamp(s.population, 0.0, static_cast<double>(housingCapacity(s)));
    normalizeJobs(s);
}

static void advanceTime(GameState& s, std::int64_t sec) {
    if (sec <= 0) return;
    const Rates r = calculateRates(s);
    const double dt = static_cast<double>(sec);
    const double foodAtStart = s.food;
    s.gold += r.goldPerSec * dt;
    s.food += r.foodPerSec * dt;
    s.science += r.sciencePerSec * dt;
    s.wood += r.woodPerSec * dt;
    s.stone += r.stonePerSec * dt;
    s.culture += r.culturePerSec * dt;
    s.population += r.populationPerSec * dt;
    clampState(s);

    if (s.population <= 0.0) {
        s.starvationSeconds = 0.0;
        return;
    }

    double starvingDuration = 0.0;
    if (foodAtStart <= 0.0) {
        if (r.foodPerSec <= 0.0) {
            starvingDuration = dt;
        }
    } else if (r.foodPerSec < 0.0) {
        const double timeToZero = foodAtStart / (-r.foodPerSec);
        if (timeToZero < dt) {
            starvingDuration = dt - timeToZero;
        }
    }

    if (s.food > 0.0) {
        s.starvationSeconds = 0.0;
    } else {
        s.starvationSeconds += starvingDuration;
        if (s.starvationSeconds >= 60.0) {
            s.population = 0.0;
            s.farmers = 0;
            s.craftsmen = 0;
            s.researchers = 0;
            s.administrators = 0;
            s.starvationSeconds = 60.0;
        }
    }
    clampState(s);
}

static bool checkVictory(const GameState& s) {
    const bool allKeyTech = s.agricultureTech > 0 && s.industryTech > 0 && s.governanceTech > 0 && s.educationTech > 0 &&
                            s.commerceTech > 0 && s.urbanPlanningTech > 0 && s.civilServiceTech > 0 &&
                            s.cultureTech > 0 && s.sanitationTech > 0;
    return s.gold >= 800'000.0 && s.science >= 220'000.0 && s.food >= 450'000.0 && s.population >= 10'000.0 &&
           s.wood >= 120'000.0 && s.stone >= 100'000.0 && s.culture >= 90'000.0 && allKeyTech;
}

static double buildingCost(double base, double growth, int level) { return base * std::pow(growth, std::max(0, level - 1)); }

class CivilizationWindow : public QMainWindow {
public:
    CivilizationWindow() : db_(resolveDatabasePath().toStdString()) {
        setWindowTitle("文明经营 (Qt)");
        resize(1180, 760);

        if (!db_.load(state_)) {
            state_.lastSavedAt = nowEpochSec();
            db_.save(state_);
        } else {
            const std::int64_t delta = std::max<std::int64_t>(0, nowEpochSec() - state_.lastSavedAt);
            advanceTime(state_, delta);
        }
        clampState(state_);

        auto* central = new QWidget(this);
        auto* root = new QHBoxLayout(central);

        auto* left = new QVBoxLayout();
        auto* right = new QVBoxLayout();

        auto* statusBox = new QGroupBox("资源与状态");
        auto* statusLayout = new QFormLayout(statusBox);

        goldLabel_ = new QLabel();
        foodLabel_ = new QLabel();
        scienceLabel_ = new QLabel();
        woodLabel_ = new QLabel();
        stoneLabel_ = new QLabel();
        cultureLabel_ = new QLabel();
        populationLabel_ = new QLabel();
        ratesLabel_ = new QLabel();
        jobsLabel_ = new QLabel();
        victoryLabel_ = new QLabel();

        statusLayout->addRow("金币", goldLabel_);
        statusLayout->addRow("粮食", foodLabel_);
        statusLayout->addRow("科技点", scienceLabel_);
        statusLayout->addRow("木材", woodLabel_);
        statusLayout->addRow("石材", stoneLabel_);
        statusLayout->addRow("文化", cultureLabel_);
        statusLayout->addRow("人口", populationLabel_);
        statusLayout->addRow("每秒变化", ratesLabel_);
        statusLayout->addRow("职业", jobsLabel_);
        statusLayout->addRow("通关进度", victoryLabel_);
        left->addWidget(statusBox);

        auto* professionBox = new QGroupBox("职业分配");
        auto* profLayout = new QGridLayout(professionBox);
        farmerSpin_ = createJobSpin();
        craftsmanSpin_ = createJobSpin();
        researcherSpin_ = createJobSpin();
        adminSpin_ = createJobSpin();
        auto* applyJobBtn = new QPushButton("应用职业分配");
        profLayout->addWidget(new QLabel("农夫"), 0, 0); profLayout->addWidget(farmerSpin_, 0, 1);
        profLayout->addWidget(new QLabel("工匠"), 1, 0); profLayout->addWidget(craftsmanSpin_, 1, 1);
        profLayout->addWidget(new QLabel("学者"), 2, 0); profLayout->addWidget(researcherSpin_, 2, 1);
        profLayout->addWidget(new QLabel("官员"), 3, 0); profLayout->addWidget(adminSpin_, 3, 1);
        profLayout->addWidget(applyJobBtn, 4, 0, 1, 2);
        left->addWidget(professionBox);

        auto* flowBox = new QGroupBox("时间与存档");
        auto* flowLayout = new QHBoxLayout(flowBox);
        gatherFoodBtn_ = new QPushButton("手动采集粮食");
        gatherGoldBtn_ = new QPushButton("手动采集金币");
        gatherScienceBtn_ = new QPushButton("手动学习知识");
        auto* saveBtn = new QPushButton("保存");
        auto* exportBtn = new QPushButton("导出存档");
        auto* importBtn = new QPushButton("导入存档");
        auto* resetBtn = new QPushButton("重置游戏");
        flowLayout->addWidget(gatherFoodBtn_);
        flowLayout->addWidget(gatherGoldBtn_);
        flowLayout->addWidget(gatherScienceBtn_);
        flowLayout->addWidget(saveBtn);
        flowLayout->addWidget(exportBtn);
        flowLayout->addWidget(importBtn);
        flowLayout->addWidget(resetBtn);
        left->addWidget(flowBox);

        auto* policyBox = new QGroupBox("政策");
        auto* policyLayout = new QHBoxLayout(policyBox);
        policyCombo_ = new QComboBox();
        policyCombo_->addItem("平衡发展", 0);
        policyCombo_->addItem("民生优先", 1);
        policyCombo_->addItem("学术优先", 2);
        policyCombo_->addItem("贸易优先", 3);
        policyLayout->addWidget(policyCombo_);
        left->addWidget(policyBox);

        auto* buildBox = new QGroupBox("建筑升级");
        auto* buildGrid = new QGridLayout(buildBox);
        farmBtn_ = addActionButton(buildGrid, 0, "农田", [&](){tryUpgradeCost(state_.farmLevel, 95, 35, 0, 0, 1.36, "农田");});
        workshopBtn_ = addActionButton(buildGrid, 1, "工坊", [&](){tryUpgradeCost(state_.workshopLevel, 130, 52, 0, 0, 1.37, "工坊");});
        academyBtn_ = addActionButton(buildGrid, 2, "学院", [&](){tryUpgradeCost(state_.academyLevel, 145, 56, 0, 0, 1.38, "学院");});
        marketBtn_ = addActionButton(buildGrid, 3, "市场", [&](){tryUpgradeCost(state_.marketLevel, 190, 70, 28, 0, 1.40, "市场");});
        housingBtn_ = addActionButton(buildGrid, 4, "民居", [&](){
            const double woodBase = state_.lumberyardLevel > 0 ? 48.0 : 0.0;
            if (tryUpgradeCost(state_.housingLevel, 120, woodBase, 0, 0, 1.35, "民居")) {
                state_.population += 2.0;
                clampState(state_);
                showInfo("民居升级成功，人口上限提升，立即新增人口 +2");
            }
        });
        universityBtn_ = addActionButton(buildGrid, 5, "大学", [&](){
            tryUpgradeCost(state_.universityLevel, 260, 95, 75, 0, 1.42, "大学");
        });
        granaryBtn_ = addActionButton(buildGrid, 6, "粮仓", [&](){tryUpgradeCost(state_.granaryLevel, 150, 55, 0, 0, 1.36, "粮仓");});
        lumberyardBtn_ = addActionButton(buildGrid, 7, "伐木场", [&](){tryUpgradeCost(state_.lumberyardLevel, 110, 0, 0, 0, 1.34, "伐木场");});
        quarryBtn_ = addActionButton(buildGrid, 8, "采石场", [&](){tryUpgradeCost(state_.quarryLevel, 165, 55, 0, 0, 1.37, "采石场");});
        theaterBtn_ = addActionButton(buildGrid, 9, "剧院", [&](){tryUpgradeCost(state_.theaterLevel, 230, 70, 55, 22, 1.40, "剧院");});
        right->addWidget(buildBox);

        auto* techBox = new QGroupBox("科技树");
        auto* techGrid = new QGridLayout(techBox);
        agricultureTechBtn_ = addTechNodeButton(techGrid, 0, "农耕", state_.agricultureTech, 90, 0, 0, 0, []([[maybe_unused]] const GameState& s){ return true; });
        industryTechBtn_ = addTechNodeButton(techGrid, 1, "手工业", state_.industryTech, 135, 0, 0, 0, [](const GameState& s){ return canResearchCrafts(s); });
        governanceTechBtn_ = addTechNodeButton(techGrid, 2, "石工学", state_.governanceTech, 210, 0, 60, 0, [](const GameState& s){ return canResearchMasonry(s); });
        educationTechBtn_ = addTechNodeButton(techGrid, 3, "教育学", state_.educationTech, 160, 0, 0, 0, [](const GameState& s){ return canResearchEducation(s); });
        commerceTechBtn_ = addTechNodeButton(techGrid, 4, "商贸学", state_.commerceTech, 240, 0, 0, 0, [](const GameState& s){ return canResearchCommerce(s); });
        urbanPlanningTechBtn_ = addTechNodeButton(techGrid, 5, "城市规划", state_.urbanPlanningTech, 360, 0, 120, 0, [](const GameState& s){ return canResearchUrbanPlanning(s); });
        civilServiceTechBtn_ = addTechNodeButton(techGrid, 6, "官僚制度", state_.civilServiceTech, 430, 0, 0, 95, [](const GameState& s){ return canResearchCivilService(s); });
        cultureTechBtn_ = addTechNodeButton(techGrid, 7, "文化研究", state_.cultureTech, 300, 65, 0, 0, [](const GameState& s){ return canResearchCulture(s); });
        sanitationTechBtn_ = addTechNodeButton(techGrid, 8, "公共卫生", state_.sanitationTech, 560, 0, 0, 220, [](const GameState& s){ return canResearchPublicHealth(s); });
        right->addWidget(techBox);

        eventLabel_ = new QLabel();
        right->addWidget(eventLabel_);
        right->addStretch();

        root->addLayout(left, 5);
        root->addLayout(right, 5);
        setCentralWidget(central);

        connect(gatherFoodBtn_, &QPushButton::clicked, this, [this]() { manualGather(0.0, 1.0, 0.0, 0.0, 0.0, 0.0, "手动采集: 粮食 +1"); });
        connect(gatherGoldBtn_, &QPushButton::clicked, this, [this]() { manualGather(1.0, 0.0, 0.0, 0.0, 0.0, 0.0, "手动采集: 金币 +1"); });
        connect(gatherScienceBtn_, &QPushButton::clicked, this, [this]() { manualGather(0.0, 0.0, 1.0, 0.0, 0.0, 0.0, "手动学习: 科技点 +1"); });
        connect(saveBtn, &QPushButton::clicked, this, [this]() { persist("已保存"); });
        connect(exportBtn, &QPushButton::clicked, this, [this]() { exportSave(); });
        connect(importBtn, &QPushButton::clicked, this, [this]() { importSave(); });
        connect(resetBtn, &QPushButton::clicked, this, [this]() { resetGame(); });
        connect(policyCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
            state_.policy = policyCombo_->itemData(idx).toInt();
            refreshUI();
        });
        connect(applyJobBtn, &QPushButton::clicked, this, [this]() { applyJobs(); });

        timer_ = new QTimer(this);
        connect(timer_, &QTimer::timeout, this, [this]() { stepAndRefresh(1, false); });
        timer_->start(1000);

        policyCombo_->setCurrentIndex(state_.policy);
        refreshUI();
        if (state_.population <= 0.0 && housingCapacity(state_) <= 0) {
            showInfo("开局无市民：先手动采集资源，优先升级民居，再等待人口增长。");
        }
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        try {
            persist("已自动保存");
            event->accept();
        } catch (const std::exception& ex) {
            QMessageBox::critical(this, "保存失败", ex.what());
            event->ignore();
        }
    }

private:
    Database db_;
    GameState state_;

    QLabel* goldLabel_ = nullptr;
    QLabel* foodLabel_ = nullptr;
    QLabel* scienceLabel_ = nullptr;
    QLabel* woodLabel_ = nullptr;
    QLabel* stoneLabel_ = nullptr;
    QLabel* cultureLabel_ = nullptr;
    QLabel* populationLabel_ = nullptr;
    QLabel* ratesLabel_ = nullptr;
    QLabel* jobsLabel_ = nullptr;
    QLabel* victoryLabel_ = nullptr;
    QLabel* eventLabel_ = nullptr;

    QSpinBox* farmerSpin_ = nullptr;
    QSpinBox* craftsmanSpin_ = nullptr;
    QSpinBox* researcherSpin_ = nullptr;
    QSpinBox* adminSpin_ = nullptr;
    QPushButton* gatherFoodBtn_ = nullptr;
    QPushButton* gatherGoldBtn_ = nullptr;
    QPushButton* gatherScienceBtn_ = nullptr;
    QComboBox* policyCombo_ = nullptr;
    QTimer* timer_ = nullptr;
    QPushButton* farmBtn_ = nullptr;
    QPushButton* workshopBtn_ = nullptr;
    QPushButton* academyBtn_ = nullptr;
    QPushButton* marketBtn_ = nullptr;
    QPushButton* housingBtn_ = nullptr;
    QPushButton* universityBtn_ = nullptr;
    QPushButton* granaryBtn_ = nullptr;
    QPushButton* lumberyardBtn_ = nullptr;
    QPushButton* quarryBtn_ = nullptr;
    QPushButton* theaterBtn_ = nullptr;
    QPushButton* agricultureTechBtn_ = nullptr;
    QPushButton* industryTechBtn_ = nullptr;
    QPushButton* governanceTechBtn_ = nullptr;
    QPushButton* educationTechBtn_ = nullptr;
    QPushButton* commerceTechBtn_ = nullptr;
    QPushButton* urbanPlanningTechBtn_ = nullptr;
    QPushButton* civilServiceTechBtn_ = nullptr;
    QPushButton* cultureTechBtn_ = nullptr;
    QPushButton* sanitationTechBtn_ = nullptr;
    bool manualGatherLockedNotified_ = false;

    QSpinBox* createJobSpin() {
        auto* spin = new QSpinBox();
        spin->setRange(0, 999999);
        return spin;
    }

    QPushButton* addActionButton(QGridLayout* layout, int row, const QString& title, const std::function<void()>& fn) {
        auto* btn = new QPushButton(QString("升级%1").arg(title));
        layout->addWidget(btn, row, 0);
        connect(btn, &QPushButton::clicked, this, [this, fn]() { fn(); refreshUI(); });
        return btn;
    }

    QPushButton* addTechNodeButton(QGridLayout* layout, int row, const QString& name, int& nodeRef,
                                   double scienceCost, double woodCost, double stoneCost, double cultureCost,
                                   const std::function<bool(const GameState&)>& prereqFn) {
        auto* btn = new QPushButton(QString("研究%1").arg(name));
        layout->addWidget(btn, row, 0);
        connect(btn, &QPushButton::clicked, this, [this, &nodeRef, name, scienceCost, woodCost, stoneCost, cultureCost, prereqFn]() {
            if (nodeRef > 0) {
                showInfo(QString("%1已完成研究").arg(name));
                return;
            }
            if (!prereqFn(state_)) {
                showInfo(QString("%1前置科技未满足").arg(name));
                return;
            }
            const double infl = techInflation(state_);
            const double sCost = scienceCost * infl;
            const double wCost = woodCost * infl;
            const double stCost = stoneCost * infl;
            const double cCost = cultureCost * infl;
            if (!spendCost(0.0, 0.0, sCost, wCost, stCost, cCost)) {
                showInfo(QString("%1研究资源不足").arg(name));
                return;
            }
            nodeRef = 1;
            showInfo(QString("%1研究完成").arg(name));
            refreshUI();
        });
        return btn;
    }

    QString buildingTooltip(const QString& name, int level, double gold, double wood, double stone, double culture,
                            const QString& bonus, const QString& unlockInfo) const {
        QString costText = QString("金币 %1").arg(QString::number(gold, 'f', 2));
        if (wood > 0.0) costText += QString(", 木材 %1").arg(QString::number(wood, 'f', 2));
        if (stone > 0.0) costText += QString(", 石材 %1").arg(QString::number(stone, 'f', 2));
        if (culture > 0.0) costText += QString(", 文化 %1").arg(QString::number(culture, 'f', 2));
        return QString("%1\\n当前等级: Lv.%2\\n下次升级花费: %3\\n升级增益: %4\\n解锁条件: %5")
            .arg(name)
            .arg(level)
            .arg(costText)
            .arg(bonus)
            .arg(unlockInfo);
    }

    QString techTooltip(const QString& name, int done, double science, double wood, double stone, double culture,
                        const QString& bonus, const QString& prereqInfo) const {
        const double infl = techInflation(state_);
        const double sCost = science * infl;
        const double wCost = wood * infl;
        const double stCost = stone * infl;
        const double cCost = culture * infl;
        QString costText = QString("科技点 %1").arg(QString::number(sCost, 'f', 2));
        if (wCost > 0.0) costText += QString(", 木材 %1").arg(QString::number(wCost, 'f', 2));
        if (stCost > 0.0) costText += QString(", 石材 %1").arg(QString::number(stCost, 'f', 2));
        if (cCost > 0.0) costText += QString(", 文化 %1").arg(QString::number(cCost, 'f', 2));
        return QString("%1\\n状态: %2\\n研究花费: %3\\n效果: %4\\n前置: %5\\n科技通胀系数: x%6")
            .arg(name)
            .arg(done > 0 ? "已完成" : "未研究")
            .arg(costText)
            .arg(bonus)
            .arg(prereqInfo)
            .arg(QString::number(infl, 'f', 2));
    }

    bool spendCost(double gold, double food, double science, double wood, double stone, double culture) {
        if (state_.gold < gold || state_.food < food || state_.science < science ||
            state_.wood < wood || state_.stone < stone || state_.culture < culture) {
            return false;
        }
        state_.gold -= gold;
        state_.food -= food;
        state_.science -= science;
        state_.wood -= wood;
        state_.stone -= stone;
        state_.culture -= culture;
        return true;
    }

    bool tryUpgradeCost(int& level, double baseGold, double baseWood, double baseStone, double baseCulture,
                        double growth, const QString& name) {
        const double goldCost = buildingCost(baseGold, growth, level);
        const double woodCost = baseWood > 0.0 ? buildingCost(baseWood, growth, level) : 0.0;
        const double stoneCost = baseStone > 0.0 ? buildingCost(baseStone, growth, level) : 0.0;
        const double cultureCost = baseCulture > 0.0 ? buildingCost(baseCulture, growth, level) : 0.0;
        if (spendCost(goldCost, 0.0, 0.0, woodCost, stoneCost, cultureCost)) {
            level++;
            showInfo(QString("%1升级成功").arg(name));
            return true;
        } else {
            showInfo(QString("%1升级资源不足").arg(name));
            return false;
        }
    }

    void applyJobs() {
        int maxWorkers = static_cast<int>(std::floor(state_.population));
        int a = farmerSpin_->value();
        int b = craftsmanSpin_->value();
        int c = researcherSpin_->value();
        int d = adminSpin_->value();
        int total = a + b + c + d;
        if (total > maxWorkers) {
            showInfo("分配人数超过总人口（取整）");
            return;
        }
        state_.farmers = a;
        state_.craftsmen = b;
        state_.researchers = c;
        state_.administrators = d;
        clampState(state_);
        showInfo("职业分配已更新");
        refreshUI();
    }

    void stepAndRefresh(std::int64_t sec, bool persistNow = true) {
        advanceTime(state_, sec);
        if (persistNow) persist("");
        refreshUI();
    }

    void manualGather(double gold, double food, double science, double wood, double stone, double culture, const QString& message) {
        if (state_.population > 0.0) {
            showInfo("当前有人口，手动采集已禁用。");
            return;
        }
        state_.gold += gold;
        state_.food += food;
        state_.science += science;
        state_.wood += wood;
        state_.stone += stone;
        state_.culture += culture;
        clampState(state_);
        persist("");
        showInfo(message);
        refreshUI();
    }

    void persist(const QString& msg) {
        state_.lastSavedAt = nowEpochSec();
        db_.save(state_);
        if (!msg.isEmpty()) eventLabel_->setText(msg);
    }

    void refreshUI() {
        clampState(state_);
        Rates r = calculateRates(state_);

        goldLabel_->setText(QString::number(state_.gold, 'f', 2));
        foodLabel_->setText(QString::number(state_.food, 'f', 2));
        scienceLabel_->setText(QString::number(state_.science, 'f', 2));
        woodLabel_->setText(QString::number(state_.wood, 'f', 2));
        stoneLabel_->setText(QString::number(state_.stone, 'f', 2));
        cultureLabel_->setText(QString::number(state_.culture, 'f', 2));
        QString popText = QString("%1 / %2").arg(QString::number(state_.population, 'f', 2)).arg(housingCapacity(state_));
        if (state_.population > 0.0 && state_.food <= 0.0) {
            popText += QString(" | 断粮计时 %1/60 秒").arg(QString::number(state_.starvationSeconds, 'f', 1));
        }
        populationLabel_->setText(popText);

        ratesLabel_->setText(QString("金 %1/s 粮 %2/s 科 %3/s 木 %4/s 石 %5/s 文 %6/s 人口 %7/s")
                                 .arg(QString::number(r.goldPerSec, 'f', 2))
                                 .arg(QString::number(r.foodPerSec, 'f', 2))
                                 .arg(QString::number(r.sciencePerSec, 'f', 2))
                                 .arg(QString::number(r.woodPerSec, 'f', 2))
                                 .arg(QString::number(r.stonePerSec, 'f', 2))
                                 .arg(QString::number(r.culturePerSec, 'f', 2))
                                 .arg(QString::number(r.populationPerSec, 'f', 3)));

        jobsLabel_->setText(QString("农夫 %1 | 工匠 %2 | 学者 %3 | 官员 %4 | 闲置 %5")
                                .arg(state_.farmers)
                                .arg(state_.craftsmen)
                                .arg(state_.researchers)
                                .arg(state_.administrators)
                                .arg(availableWorkers(state_)));

        farmerSpin_->setValue(state_.farmers);
        craftsmanSpin_->setValue(state_.craftsmen);
        researcherSpin_->setValue(state_.researchers);
        adminSpin_->setValue(state_.administrators);

        victoryLabel_->setText(QString("金%1/800000 粮%2/450000 科%3/220000 木%4/120000 石%5/100000 文%6/90000 人口%7/10000")
                                   .arg(static_cast<int>(state_.gold))
                                   .arg(static_cast<int>(state_.food))
                                   .arg(static_cast<int>(state_.science))
                                   .arg(static_cast<int>(state_.wood))
                                   .arg(static_cast<int>(state_.stone))
                                   .arg(static_cast<int>(state_.culture))
                                   .arg(static_cast<int>(state_.population)));

        const bool farmUnlocked = unlockedFarm(state_);
        const bool workshopUnlocked = unlockedWorkshop(state_);
        const bool academyUnlocked = unlockedAcademy(state_);
        const bool granaryUnlocked = unlockedGranary(state_);
        const bool lumberUnlocked = unlockedLumberyard(state_);
        const bool quarryUnlocked = unlockedQuarry(state_);
        const bool marketUnlocked = unlockedMarket(state_);
        const bool uniUnlocked = unlockedUniversity(state_);
        const bool theaterUnlocked = unlockedTheater(state_);

        farmBtn_->setEnabled(farmUnlocked);
        workshopBtn_->setEnabled(workshopUnlocked);
        academyBtn_->setEnabled(academyUnlocked);
        marketBtn_->setEnabled(marketUnlocked);
        universityBtn_->setEnabled(uniUnlocked);
        granaryBtn_->setEnabled(granaryUnlocked);
        lumberyardBtn_->setEnabled(lumberUnlocked);
        quarryBtn_->setEnabled(quarryUnlocked);
        theaterBtn_->setEnabled(theaterUnlocked);

        farmBtn_->setToolTip(buildingTooltip("农田", state_.farmLevel,
            buildingCost(95, 1.36, state_.farmLevel), buildingCost(35, 1.36, state_.farmLevel), 0, 0,
            "提高粮食基础产出和农夫效率", "需要科技: 农耕"));
        workshopBtn_->setToolTip(buildingTooltip("工坊", state_.workshopLevel,
            buildingCost(130, 1.37, state_.workshopLevel), buildingCost(52, 1.37, state_.workshopLevel), 0, 0,
            "提高金币产出并提升工匠效率", "需要科技: 手工业"));
        academyBtn_->setToolTip(buildingTooltip("学院", state_.academyLevel,
            buildingCost(145, 1.38, state_.academyLevel), buildingCost(56, 1.38, state_.academyLevel), 0, 0,
            "提高科技产出并提升学者效率", "需要科技: 教育学"));
        marketBtn_->setToolTip(buildingTooltip("市场", state_.marketLevel,
            buildingCost(190, 1.40, state_.marketLevel), buildingCost(70, 1.40, state_.marketLevel), buildingCost(28, 1.40, state_.marketLevel), 0,
            "显著提高金币产出", "需要科技: 商贸学"));
        const double housingWoodCost = state_.lumberyardLevel > 0 ? buildingCost(48, 1.35, state_.housingLevel) : 0.0;
        const QString housingUnlockInfo = state_.lumberyardLevel > 0
            ? "已具备稳定木材来源(伐木场>=1)，当前升级需木材"
            : "未具备稳定木材来源(伐木场=0)，当前升级不需木材";
        housingBtn_->setToolTip(buildingTooltip("民居", state_.housingLevel,
            buildingCost(120, 1.35, state_.housingLevel), housingWoodCost, 0, 0,
            "提高人口上限，并在每次升级后立即新增人口 +2", housingUnlockInfo));
        universityBtn_->setToolTip(buildingTooltip("大学", state_.universityLevel,
            buildingCost(260, 1.42, state_.universityLevel), buildingCost(95, 1.42, state_.universityLevel), buildingCost(75, 1.42, state_.universityLevel), 0,
            "大幅提高科技产出", "需要科技: 城市规划"));
        granaryBtn_->setToolTip(buildingTooltip("粮仓", state_.granaryLevel,
            buildingCost(150, 1.36, state_.granaryLevel), buildingCost(55, 1.36, state_.granaryLevel), 0, 0,
            "提高粮食产出并扩容人口上限", "需要科技: 农耕"));
        lumberyardBtn_->setToolTip(buildingTooltip("伐木场", state_.lumberyardLevel,
            buildingCost(110, 1.34, state_.lumberyardLevel), 0, 0, 0,
            "提供木材资源", "需要科技: 手工业"));
        quarryBtn_->setToolTip(buildingTooltip("采石场", state_.quarryLevel,
            buildingCost(165, 1.37, state_.quarryLevel), buildingCost(55, 1.37, state_.quarryLevel), 0, 0,
            "提供石材资源", "需要科技: 石工学"));
        theaterBtn_->setToolTip(buildingTooltip("剧院", state_.theaterLevel,
            buildingCost(230, 1.40, state_.theaterLevel), buildingCost(70, 1.40, state_.theaterLevel), buildingCost(55, 1.40, state_.theaterLevel), buildingCost(22, 1.40, state_.theaterLevel),
            "提供文化资源", "需要科技: 文化研究"));

        agricultureTechBtn_->setEnabled(state_.agricultureTech == 0);
        industryTechBtn_->setEnabled(state_.industryTech == 0 && canResearchCrafts(state_));
        governanceTechBtn_->setEnabled(state_.governanceTech == 0 && canResearchMasonry(state_));
        educationTechBtn_->setEnabled(state_.educationTech == 0 && canResearchEducation(state_));
        commerceTechBtn_->setEnabled(state_.commerceTech == 0 && canResearchCommerce(state_));
        urbanPlanningTechBtn_->setEnabled(state_.urbanPlanningTech == 0 && canResearchUrbanPlanning(state_));
        civilServiceTechBtn_->setEnabled(state_.civilServiceTech == 0 && canResearchCivilService(state_));
        cultureTechBtn_->setEnabled(state_.cultureTech == 0 && canResearchCulture(state_));
        sanitationTechBtn_->setEnabled(state_.sanitationTech == 0 && canResearchPublicHealth(state_));

        agricultureTechBtn_->setToolTip(techTooltip("农耕", state_.agricultureTech, 90, 0, 0, 0, "粮食产出 +15%，解锁农田/粮仓", "无"));
        industryTechBtn_->setToolTip(techTooltip("手工业", state_.industryTech, 135, 0, 0, 0, "金币 +10%，木材 +15%，解锁工坊/伐木场", "前置: 农耕"));
        governanceTechBtn_->setToolTip(techTooltip("石工学", state_.governanceTech, 210, 0, 60, 0, "石材 +20%，解锁采石场", "前置: 手工业"));
        educationTechBtn_->setToolTip(techTooltip("教育学", state_.educationTech, 160, 0, 0, 0, "科技产出 +15%，解锁学院", "前置: 农耕"));
        commerceTechBtn_->setToolTip(techTooltip("商贸学", state_.commerceTech, 240, 0, 0, 0, "金币 +15%，文化 +10%，解锁市场", "前置: 手工业"));
        urbanPlanningTechBtn_->setToolTip(techTooltip("城市规划", state_.urbanPlanningTech, 360, 0, 120, 0, "全局产出 +10%，人口上限 +60，解锁大学", "前置: 石工学 + 教育学"));
        civilServiceTechBtn_->setToolTip(techTooltip("官僚制度", state_.civilServiceTech, 430, 0, 0, 95, "文化 +20%，金币 +8%", "前置: 城市规划 + 商贸学"));
        cultureTechBtn_->setToolTip(techTooltip("文化研究", state_.cultureTech, 300, 65, 0, 0, "文化 +30%，科技 +10%，解锁剧院", "前置: 教育学"));
        sanitationTechBtn_->setToolTip(techTooltip("公共卫生", state_.sanitationTech, 560, 0, 0, 220, "降低粮食消耗并提高人口增长", "前置: 官僚制度 + 文化研究"));

        const bool lockManualGather = (state_.population > 0.0);
        gatherFoodBtn_->setEnabled(!lockManualGather);
        gatherGoldBtn_->setEnabled(!lockManualGather);
        gatherScienceBtn_->setEnabled(!lockManualGather);
        if (lockManualGather) {
            gatherFoodBtn_->setToolTip("当前有人口，手动采集已禁用。");
            gatherGoldBtn_->setToolTip("当前有人口，手动采集已禁用。");
            gatherScienceBtn_->setToolTip("当前有人口，手动采集已禁用。");
            if (!manualGatherLockedNotified_) {
                showInfo("当前有人口，手动采集已禁用。");
                manualGatherLockedNotified_ = true;
            }
        } else {
            manualGatherLockedNotified_ = false;
            if (state_.population <= 0.0) {
                gatherFoodBtn_->setToolTip("人口归零，手动采集已恢复");
                gatherGoldBtn_->setToolTip("人口归零，手动采集已恢复");
                gatherScienceBtn_->setToolTip("人口归零，手动采集已恢复");
            } else {
                gatherFoodBtn_->setToolTip("开局可手动采集，完成首个建筑或科技后会禁用");
                gatherGoldBtn_->setToolTip("开局可手动采集，完成首个建筑或科技后会禁用");
                gatherScienceBtn_->setToolTip("开局可手动采集，完成首个建筑或科技后会禁用");
            }
        }

        setWindowTitle(QString("文明经营 (Qt) - 政策: %1").arg(QString::fromStdString(policyName(state_.policy))));
        if (checkVictory(state_)) {
            eventLabel_->setText("恭喜通关：文明已达到最终目标");
        }
        persist("");
    }

    void showInfo(const QString& text) {
        eventLabel_->setText(text);
    }

    QJsonObject stateToJson() const {
        QJsonObject obj;
        obj["gold"] = state_.gold;
        obj["food"] = state_.food;
        obj["science"] = state_.science;
        obj["wood"] = state_.wood;
        obj["stone"] = state_.stone;
        obj["culture"] = state_.culture;
        obj["population"] = state_.population;
        obj["farmers"] = state_.farmers;
        obj["craftsmen"] = state_.craftsmen;
        obj["researchers"] = state_.researchers;
        obj["administrators"] = state_.administrators;
        obj["farmLevel"] = state_.farmLevel;
        obj["workshopLevel"] = state_.workshopLevel;
        obj["academyLevel"] = state_.academyLevel;
        obj["marketLevel"] = state_.marketLevel;
        obj["housingLevel"] = state_.housingLevel;
        obj["universityLevel"] = state_.universityLevel;
        obj["granaryLevel"] = state_.granaryLevel;
        obj["lumberyardLevel"] = state_.lumberyardLevel;
        obj["quarryLevel"] = state_.quarryLevel;
        obj["theaterLevel"] = state_.theaterLevel;
        obj["agricultureTech"] = state_.agricultureTech;
        obj["industryTech"] = state_.industryTech;
        obj["governanceTech"] = state_.governanceTech;
        obj["educationTech"] = state_.educationTech;
        obj["commerceTech"] = state_.commerceTech;
        obj["sanitationTech"] = state_.sanitationTech;
        obj["urbanPlanningTech"] = state_.urbanPlanningTech;
        obj["civilServiceTech"] = state_.civilServiceTech;
        obj["cultureTech"] = state_.cultureTech;
        obj["starvationSeconds"] = state_.starvationSeconds;
        obj["policy"] = state_.policy;
        obj["lastSavedAt"] = static_cast<qint64>(state_.lastSavedAt);
        obj["schemaVersion"] = 1;
        return obj;
    }

    bool jsonToState(const QJsonObject& obj, GameState& out, QString& error) {
        auto getDouble = [&](const char* key, double& target) -> bool {
            if (!obj.contains(key) || !obj.value(key).isDouble()) {
                error = QString("缺少或非法字段: %1").arg(key);
                return false;
            }
            target = obj.value(key).toDouble();
            return true;
        };
        auto getInt = [&](const char* key, int& target) -> bool {
            if (!obj.contains(key) || !obj.value(key).isDouble()) {
                error = QString("缺少或非法字段: %1").arg(key);
                return false;
            }
            target = obj.value(key).toInt();
            return true;
        };

        if (!getDouble("gold", out.gold)) return false;
        if (!getDouble("food", out.food)) return false;
        if (!getDouble("science", out.science)) return false;
        if (!getDouble("wood", out.wood)) return false;
        if (!getDouble("stone", out.stone)) return false;
        if (!getDouble("culture", out.culture)) return false;
        if (!getDouble("population", out.population)) return false;
        if (!getInt("farmers", out.farmers)) return false;
        if (!getInt("craftsmen", out.craftsmen)) return false;
        if (!getInt("researchers", out.researchers)) return false;
        if (!getInt("administrators", out.administrators)) return false;
        if (!getInt("farmLevel", out.farmLevel)) return false;
        if (!getInt("workshopLevel", out.workshopLevel)) return false;
        if (!getInt("academyLevel", out.academyLevel)) return false;
        if (!getInt("marketLevel", out.marketLevel)) return false;
        if (!getInt("housingLevel", out.housingLevel)) return false;
        if (!getInt("universityLevel", out.universityLevel)) return false;
        if (!getInt("granaryLevel", out.granaryLevel)) return false;
        if (!getInt("lumberyardLevel", out.lumberyardLevel)) return false;
        if (!getInt("quarryLevel", out.quarryLevel)) return false;
        if (!getInt("theaterLevel", out.theaterLevel)) return false;
        if (!getInt("agricultureTech", out.agricultureTech)) return false;
        if (!getInt("industryTech", out.industryTech)) return false;
        if (!getInt("governanceTech", out.governanceTech)) return false;
        if (!getInt("educationTech", out.educationTech)) return false;
        if (!getInt("commerceTech", out.commerceTech)) return false;
        if (!getInt("sanitationTech", out.sanitationTech)) return false;
        if (!getInt("urbanPlanningTech", out.urbanPlanningTech)) return false;
        if (!getInt("civilServiceTech", out.civilServiceTech)) return false;
        if (!getInt("cultureTech", out.cultureTech)) return false;
        if (obj.contains("starvationSeconds") && obj.value("starvationSeconds").isDouble()) {
            out.starvationSeconds = obj.value("starvationSeconds").toDouble();
        } else {
            out.starvationSeconds = 0.0;
        }
        if (!getInt("policy", out.policy)) return false;

        if (obj.contains("lastSavedAt") && obj.value("lastSavedAt").isDouble()) {
            out.lastSavedAt = static_cast<std::int64_t>(obj.value("lastSavedAt").toDouble());
        } else {
            out.lastSavedAt = nowEpochSec();
        }
        return true;
    }

    void exportSave() {
        const QString path = QFileDialog::getSaveFileName(
            this, "导出存档", "civilization_save.json", "JSON Files (*.json)");
        if (path.isEmpty()) return;

        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QMessageBox::warning(this, "导出失败", "无法写入文件。");
            return;
        }
        const QJsonDocument doc(stateToJson());
        file.write(doc.toJson(QJsonDocument::Indented));
        file.close();
        showInfo(QString("导出成功: %1").arg(path));
    }

    void importSave() {
        const QString path = QFileDialog::getOpenFileName(
            this, "导入存档", QString(), "JSON Files (*.json)");
        if (path.isEmpty()) return;

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, "导入失败", "无法读取文件。");
            return;
        }
        const QByteArray content = file.readAll();
        file.close();

        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(content, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            QMessageBox::warning(this, "导入失败", "JSON 格式无效。");
            return;
        }

        GameState next = state_;
        QString err;
        if (!jsonToState(doc.object(), next, err)) {
            QMessageBox::warning(this, "导入失败", err);
            return;
        }

        state_ = next;
        clampState(state_);
        persist("导入成功并已保存");
        refreshUI();
    }

    void resetGame() {
        const auto reply = QMessageBox::question(
            this,
            "确认重置",
            "将重置当前文明进度并覆盖存档，是否继续？",
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (reply != QMessageBox::Yes) return;

        state_ = GameState();
        clampState(state_);
        persist("已重置并保存");
        refreshUI();
    }
};

int main(int argc, char* argv[]) {
    QCoreApplication::setOrganizationName("Civilization");
    QCoreApplication::setApplicationName("Civilization");
    QApplication app(argc, argv);
    try {
        CivilizationWindow w;
        w.show();
        return app.exec();
    } catch (const std::exception& ex) {
        QMessageBox::critical(nullptr, "启动失败", ex.what());
        return 1;
    }
}
