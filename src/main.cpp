#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#include <sqlite3.h>

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QGroupBox>
#include <QGraphicsTextItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QInputDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPointF>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QScrollArea>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

enum class TerrainType { Plain, Forest, Mountain, Water };
struct MapTile {
    TerrainType terrain = TerrainType::Plain;
    int cityId = 0; // 0 for no city
};

enum class WeatherType { Clear = 0, Sunny = 1, Rain = 2, Storm = 3, Drought = 4, Snow = 5 };

static const char* weatherName(WeatherType w) {
    switch (w) {
    case WeatherType::Clear: return "晴朗";
    case WeatherType::Sunny: return "阳光";
    case WeatherType::Rain: return "降雨";
    case WeatherType::Storm: return "风暴";
    case WeatherType::Drought: return "干旱";
    case WeatherType::Snow: return "寒雪";
    }
    return "未知";
}

enum class GameEventType { Recruit, Transfer, March };
struct GameEvent {
    GameEventType type;
    int cityId; // source city
    qint64 completionTime;
    QJsonObject payload;
};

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
    double metal = 0.0;
    double faith = 0.0;
    double iron = 0.0;
    double horses = 0.0;
    double salt = 0.0;
    double cloth = 0.0;

    double population = 0.0;
    int farmers = 0;
    int craftsmen = 0;
    int researchers = 0;
    int administrators = 0;
    int militia = 0;
    int swordsmen = 0;
    int cavalry = 0;
    int archers = 0;
    int pikemen = 0;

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
    int foundryLevel = 0;
    int shrineLevel = 0;
    int saltworksLevel = 0;
    int textileLevel = 0;
    int wallLevel = 0;

    int agricultureTech = 0;
    int industryTech = 0;
    int governanceTech = 0;
    int educationTech = 0;
    int commerceTech = 0;
    int sanitationTech = 0;
    int urbanPlanningTech = 0;
    int civilServiceTech = 0;
    int cultureTech = 0;
    int metallurgyTech = 0;
    int theologyTech = 0;
    int engineeringTech = 0;
    int navigationTech = 0;
    int philosophyTech = 0;
    int logisticsTech = 0;
    int saltTech = 0;
    int bankingTech = 0;
    int textileTech = 0;
    int militaryTech = 0;
    int cavalryTech = 0;
    int armorTech = 0;
    int siegeTech = 0;
    int archeryTech = 0;
    int pikeTech = 0;

    // Politics is a tech-tree-like system. Each tier is mutually exclusive (0 = none, 1/2 = chosen option).
    int politicsTier1 = 0;
    int politicsTier2 = 0;
    int politicsTier3 = 0;
    int politicsTier4 = 0;
    int politicsTier5 = 0;
    int politicsTier6 = 0;
    int foreignTradeCount = 0;
    int militaryPolicy = 0;
    int roadLevel = 0;
    int weatherType = 0;

    // Legacy "policy" (old combo). Kept for backward compatibility; once any politics is chosen, it is ignored.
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
    double metalPerSec = 0.0;
    double faithPerSec = 0.0;
    double ironPerSec = 0.0;
    double horsesPerSec = 0.0;
    double saltPerSec = 0.0;
    double clothPerSec = 0.0;
    double populationPerSec = 0.0;
};

class Database {
public:
    struct CityInfo {
        int id = 0;
        std::string name;
        int gridX = 0;
        int gridY = 0;
    };
    struct Totals {
        double gold = 0.0;
        double food = 0.0;
        double science = 0.0;
        double wood = 0.0;
        double stone = 0.0;
        double culture = 0.0;
        double metal = 0.0;
        double faith = 0.0;
        double cloth = 0.0;
        double population = 0.0;
        int cityCount = 0;
    };

    explicit Database(const std::string& dbPath) {
        if (sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK) {
            std::string message = sqlite3_errmsg(db_);
            sqlite3_close(db_);
            db_ = nullptr;
            throw std::runtime_error("Failed to open database: " + message);
        }

        exec("PRAGMA journal_mode=WAL;");
        createLegacySaveSlot();
        createCityTables();
        migrateLegacySchema();
        seedIfEmpty();
    }

    ~Database() {
        if (db_ != nullptr) {
            sqlite3_close(db_);
        }
    }

    std::vector<CityInfo> listCities() {
        std::vector<CityInfo> items;
        const char* sql = "SELECT id, name, grid_x, grid_y FROM city_meta ORDER BY id;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare city list query.");
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            CityInfo info;
            info.id = sqlite3_column_int(stmt, 0);
            const unsigned char* text = sqlite3_column_text(stmt, 1);
            if (text != nullptr) info.name = reinterpret_cast<const char*>(text);
            info.gridX = sqlite3_column_int(stmt, 2);
            info.gridY = sqlite3_column_int(stmt, 3);
            items.push_back(info);
        }
        sqlite3_finalize(stmt);
        return items;
    }

    std::string cityName(int id) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "SELECT name FROM city_meta WHERE id=?;", -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare city name query.");
        }
        sqlite3_bind_int(stmt, 1, id);
        std::string name = "未知城市";
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* text = sqlite3_column_text(stmt, 0);
            if (text != nullptr) name = reinterpret_cast<const char*>(text);
        }
        sqlite3_finalize(stmt);
        return name;
    }

    void renameCity(int id, const std::string& name) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "UPDATE city_meta SET name=? WHERE id=?;", -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare city rename.");
        }
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, id);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to rename city.");
        }
        sqlite3_finalize(stmt);
    }

    int activeCityId() {
        const std::string val = getMetaValue("active_city_id");
        if (val.empty()) return 1;
        try {
            return std::max(1, std::stoi(val));
        } catch (...) {
            return 1;
        }
    }

    void setActiveCityId(int id) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO game_meta(key, value) VALUES('active_city_id', ?);",
                               -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare meta update.");
        }
        sqlite3_bind_text(stmt, 1, std::to_string(id).c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to update active city.");
        }
        sqlite3_finalize(stmt);
    }

    void upsertCityMeta(int id, const std::string& name, int gridX, int gridY) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO city_meta(id, name, grid_x, grid_y) VALUES(?, ?, ?, ?);",
                               -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare city meta upsert.");
        }
        sqlite3_bind_int(stmt, 1, id);
        sqlite3_bind_text(stmt, 2, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 3, gridX);
        sqlite3_bind_int(stmt, 4, gridY);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to upsert city meta.");
        }
        sqlite3_finalize(stmt);
    }

    void removeCitiesNotIn(const std::vector<int>& ids) {
        if (ids.empty()) {
            exec("DELETE FROM city_state;");
            exec("DELETE FROM city_meta;");
            return;
        }
        std::string list;
        for (size_t i = 0; i < ids.size(); ++i) {
            if (i > 0) list += ",";
            list += std::to_string(ids[i]);
        }
        exec("DELETE FROM city_state WHERE id NOT IN (" + list + ");");
        exec("DELETE FROM city_meta WHERE id NOT IN (" + list + ");");
    }

    std::string getMeta(const std::string& key) {
        return getMetaValue(key);
    }

    void setMeta(const std::string& key, const std::string& value) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO game_meta(key, value) VALUES(?, ?);",
                               -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare meta update.");
        }
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, value.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to update meta.");
        }
        sqlite3_finalize(stmt);
    }

    bool loadCity(int id, GameState& state) {
        const char* sql =
            "SELECT gold, food, science, wood, stone, culture, metal, faith, "
            "iron, horses, population, "
            "farmers, craftsmen, researchers, administrators, militia, swordsmen, cavalry, archers, pikemen, "
            "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, foundry_level, shrine_level, "
            "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, metallurgy_tech, theology_tech, "
            "engineering_tech, navigation_tech, philosophy_tech, logistics_tech, "
            "military_tech, cavalry_tech, armor_tech, siege_tech, archery_tech, pike_tech, "
            "politics_tier1, politics_tier2, politics_tier3, politics_tier4, "
            "foreign_trade_count, military_policy, road_level, "
            "starvation_seconds, policy, last_saved_at, wall_level, "
            "salt, saltworks_level, salt_tech, banking_tech, politics_tier5, "
            "cloth, textile_level, textile_tech, politics_tier6 "
            "FROM city_state WHERE id=?;";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare load query.");
        }
        sqlite3_bind_int(stmt, 1, id);

        const int rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) {
            state.gold = sqlite3_column_double(stmt, 0);
            state.food = sqlite3_column_double(stmt, 1);
            state.science = sqlite3_column_double(stmt, 2);
            state.wood = sqlite3_column_double(stmt, 3);
            state.stone = sqlite3_column_double(stmt, 4);
            state.culture = sqlite3_column_double(stmt, 5);
            state.metal = sqlite3_column_double(stmt, 6);
            state.faith = sqlite3_column_double(stmt, 7);
            state.iron = sqlite3_column_double(stmt, 8);
            state.horses = sqlite3_column_double(stmt, 9);
            state.population = sqlite3_column_double(stmt, 10);
            state.farmers = sqlite3_column_int(stmt, 11);
            state.craftsmen = sqlite3_column_int(stmt, 12);
            state.researchers = sqlite3_column_int(stmt, 13);
            state.administrators = sqlite3_column_int(stmt, 14);
            state.militia = sqlite3_column_int(stmt, 15);
            state.swordsmen = sqlite3_column_int(stmt, 16);
            state.cavalry = sqlite3_column_int(stmt, 17);
            state.archers = sqlite3_column_int(stmt, 18);
            state.pikemen = sqlite3_column_int(stmt, 19);
            state.farmLevel = sqlite3_column_int(stmt, 20);
            state.workshopLevel = sqlite3_column_int(stmt, 21);
            state.academyLevel = sqlite3_column_int(stmt, 22);
            state.marketLevel = sqlite3_column_int(stmt, 23);
            state.housingLevel = sqlite3_column_int(stmt, 24);
            state.universityLevel = sqlite3_column_int(stmt, 25);
            state.granaryLevel = sqlite3_column_int(stmt, 26);
            state.lumberyardLevel = sqlite3_column_int(stmt, 27);
            state.quarryLevel = sqlite3_column_int(stmt, 28);
            state.theaterLevel = sqlite3_column_int(stmt, 29);
            state.foundryLevel = sqlite3_column_int(stmt, 30);
            state.shrineLevel = sqlite3_column_int(stmt, 31);
            state.agricultureTech = sqlite3_column_int(stmt, 32);
            state.industryTech = sqlite3_column_int(stmt, 33);
            state.governanceTech = sqlite3_column_int(stmt, 34);
            state.educationTech = sqlite3_column_int(stmt, 35);
            state.commerceTech = sqlite3_column_int(stmt, 36);
            state.sanitationTech = sqlite3_column_int(stmt, 37);
            state.urbanPlanningTech = sqlite3_column_int(stmt, 38);
            state.civilServiceTech = sqlite3_column_int(stmt, 39);
            state.cultureTech = sqlite3_column_int(stmt, 40);
            state.metallurgyTech = sqlite3_column_int(stmt, 41);
            state.theologyTech = sqlite3_column_int(stmt, 42);
            state.engineeringTech = sqlite3_column_int(stmt, 43);
            state.navigationTech = sqlite3_column_int(stmt, 44);
            state.philosophyTech = sqlite3_column_int(stmt, 45);
            state.logisticsTech = sqlite3_column_int(stmt, 46);
            state.militaryTech = sqlite3_column_int(stmt, 47);
            state.cavalryTech = sqlite3_column_int(stmt, 48);
            state.armorTech = sqlite3_column_int(stmt, 49);
            state.siegeTech = sqlite3_column_int(stmt, 50);
            state.archeryTech = sqlite3_column_int(stmt, 51);
            state.pikeTech = sqlite3_column_int(stmt, 52);
            state.politicsTier1 = sqlite3_column_int(stmt, 53);
            state.politicsTier2 = sqlite3_column_int(stmt, 54);
            state.politicsTier3 = sqlite3_column_int(stmt, 55);
            state.politicsTier4 = sqlite3_column_int(stmt, 56);
            state.foreignTradeCount = sqlite3_column_int(stmt, 57);
            state.militaryPolicy = sqlite3_column_int(stmt, 58);
            state.roadLevel = sqlite3_column_int(stmt, 59);
            state.starvationSeconds = sqlite3_column_double(stmt, 60);
            state.policy = sqlite3_column_int(stmt, 61);
            state.lastSavedAt = sqlite3_column_int64(stmt, 62);
            state.wallLevel = sqlite3_column_int(stmt, 63);
            state.salt = sqlite3_column_double(stmt, 64);
            state.saltworksLevel = sqlite3_column_int(stmt, 65);
            state.saltTech = sqlite3_column_int(stmt, 66);
            state.bankingTech = sqlite3_column_int(stmt, 67);
            state.politicsTier5 = sqlite3_column_int(stmt, 68);
            state.cloth = sqlite3_column_double(stmt, 69);
            state.textileLevel = sqlite3_column_int(stmt, 70);
            state.textileTech = sqlite3_column_int(stmt, 71);
            state.politicsTier6 = sqlite3_column_int(stmt, 72);
            sqlite3_finalize(stmt);
            return true;
        }

        sqlite3_finalize(stmt);
        return false;
    }

    void saveCity(int id, const GameState& state) {
        const char* sql =
            "INSERT INTO city_state("
            "id, gold, food, science, wood, stone, culture, metal, faith, "
            "iron, horses, population, "
            "farmers, craftsmen, researchers, administrators, militia, swordsmen, cavalry, archers, pikemen, "
            "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, foundry_level, shrine_level, "
            "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, metallurgy_tech, theology_tech, "
            "engineering_tech, navigation_tech, philosophy_tech, logistics_tech, "
            "military_tech, cavalry_tech, armor_tech, siege_tech, archery_tech, pike_tech, "
            "politics_tier1, politics_tier2, politics_tier3, politics_tier4, "
            "foreign_trade_count, military_policy, road_level, "
            "starvation_seconds, policy, last_saved_at, wall_level, "
            "salt, saltworks_level, salt_tech, banking_tech, politics_tier5, cloth, textile_level, textile_tech, politics_tier6"
            ") VALUES ("
            "?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
            "?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?"
            ") ON CONFLICT(id) DO UPDATE SET "
            "gold=excluded.gold, food=excluded.food, science=excluded.science, wood=excluded.wood, stone=excluded.stone, culture=excluded.culture, metal=excluded.metal, faith=excluded.faith, "
            "iron=excluded.iron, horses=excluded.horses, population=excluded.population, "
            "farmers=excluded.farmers, craftsmen=excluded.craftsmen, researchers=excluded.researchers, administrators=excluded.administrators, militia=excluded.militia, swordsmen=excluded.swordsmen, cavalry=excluded.cavalry, archers=excluded.archers, pikemen=excluded.pikemen, "
            "farm_level=excluded.farm_level, workshop_level=excluded.workshop_level, academy_level=excluded.academy_level, "
            "market_level=excluded.market_level, housing_level=excluded.housing_level, university_level=excluded.university_level, granary_level=excluded.granary_level, lumberyard_level=excluded.lumberyard_level, quarry_level=excluded.quarry_level, theater_level=excluded.theater_level, foundry_level=excluded.foundry_level, shrine_level=excluded.shrine_level, "
            "agriculture_tech=excluded.agriculture_tech, industry_tech=excluded.industry_tech, governance_tech=excluded.governance_tech, "
            "education_tech=excluded.education_tech, commerce_tech=excluded.commerce_tech, sanitation_tech=excluded.sanitation_tech, urban_planning_tech=excluded.urban_planning_tech, civil_service_tech=excluded.civil_service_tech, culture_tech=excluded.culture_tech, metallurgy_tech=excluded.metallurgy_tech, theology_tech=excluded.theology_tech, "
            "engineering_tech=excluded.engineering_tech, navigation_tech=excluded.navigation_tech, philosophy_tech=excluded.philosophy_tech, logistics_tech=excluded.logistics_tech, "
            "military_tech=excluded.military_tech, cavalry_tech=excluded.cavalry_tech, armor_tech=excluded.armor_tech, siege_tech=excluded.siege_tech, archery_tech=excluded.archery_tech, pike_tech=excluded.pike_tech, "
            "politics_tier1=excluded.politics_tier1, politics_tier2=excluded.politics_tier2, politics_tier3=excluded.politics_tier3, politics_tier4=excluded.politics_tier4, politics_tier5=excluded.politics_tier5, "
            "foreign_trade_count=excluded.foreign_trade_count, military_policy=excluded.military_policy, road_level=excluded.road_level, "
            "starvation_seconds=excluded.starvation_seconds, policy=excluded.policy, last_saved_at=excluded.last_saved_at, wall_level=excluded.wall_level, "
            "salt=excluded.salt, saltworks_level=excluded.saltworks_level, salt_tech=excluded.salt_tech, banking_tech=excluded.banking_tech, politics_tier5=excluded.politics_tier5, "
            "cloth=excluded.cloth, textile_level=excluded.textile_level, textile_tech=excluded.textile_tech, politics_tier6=excluded.politics_tier6;";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare save query.");
        }

        sqlite3_bind_int(stmt, 1, id);
        sqlite3_bind_double(stmt, 2, state.gold);
        sqlite3_bind_double(stmt, 3, state.food);
        sqlite3_bind_double(stmt, 4, state.science);
        sqlite3_bind_double(stmt, 5, state.wood);
        sqlite3_bind_double(stmt, 6, state.stone);
        sqlite3_bind_double(stmt, 7, state.culture);
        sqlite3_bind_double(stmt, 8, state.metal);
        sqlite3_bind_double(stmt, 9, state.faith);
        sqlite3_bind_double(stmt, 10, state.iron);
        sqlite3_bind_double(stmt, 11, state.horses);
        sqlite3_bind_double(stmt, 12, state.population);
        sqlite3_bind_int(stmt, 13, state.farmers);
        sqlite3_bind_int(stmt, 14, state.craftsmen);
        sqlite3_bind_int(stmt, 15, state.researchers);
        sqlite3_bind_int(stmt, 16, state.administrators);
        sqlite3_bind_int(stmt, 17, state.militia);
        sqlite3_bind_int(stmt, 18, state.swordsmen);
        sqlite3_bind_int(stmt, 19, state.cavalry);
        sqlite3_bind_int(stmt, 20, state.archers);
        sqlite3_bind_int(stmt, 21, state.pikemen);
        sqlite3_bind_int(stmt, 22, state.farmLevel);
        sqlite3_bind_int(stmt, 23, state.workshopLevel);
        sqlite3_bind_int(stmt, 24, state.academyLevel);
        sqlite3_bind_int(stmt, 25, state.marketLevel);
        sqlite3_bind_int(stmt, 26, state.housingLevel);
        sqlite3_bind_int(stmt, 27, state.universityLevel);
        sqlite3_bind_int(stmt, 28, state.granaryLevel);
        sqlite3_bind_int(stmt, 29, state.lumberyardLevel);
        sqlite3_bind_int(stmt, 30, state.quarryLevel);
        sqlite3_bind_int(stmt, 31, state.theaterLevel);
        sqlite3_bind_int(stmt, 32, state.foundryLevel);
        sqlite3_bind_int(stmt, 33, state.shrineLevel);
        sqlite3_bind_int(stmt, 34, state.agricultureTech);
        sqlite3_bind_int(stmt, 35, state.industryTech);
        sqlite3_bind_int(stmt, 36, state.governanceTech);
        sqlite3_bind_int(stmt, 37, state.educationTech);
        sqlite3_bind_int(stmt, 38, state.commerceTech);
        sqlite3_bind_int(stmt, 39, state.sanitationTech);
        sqlite3_bind_int(stmt, 40, state.urbanPlanningTech);
        sqlite3_bind_int(stmt, 41, state.civilServiceTech);
        sqlite3_bind_int(stmt, 42, state.cultureTech);
        sqlite3_bind_int(stmt, 43, state.metallurgyTech);
        sqlite3_bind_int(stmt, 44, state.theologyTech);
        sqlite3_bind_int(stmt, 45, state.engineeringTech);
        sqlite3_bind_int(stmt, 46, state.navigationTech);
        sqlite3_bind_int(stmt, 47, state.philosophyTech);
        sqlite3_bind_int(stmt, 48, state.logisticsTech);
        sqlite3_bind_int(stmt, 49, state.militaryTech);
        sqlite3_bind_int(stmt, 50, state.cavalryTech);
        sqlite3_bind_int(stmt, 51, state.armorTech);
        sqlite3_bind_int(stmt, 52, state.siegeTech);
        sqlite3_bind_int(stmt, 53, state.archeryTech);
        sqlite3_bind_int(stmt, 54, state.pikeTech);
        sqlite3_bind_int(stmt, 55, state.politicsTier1);
        sqlite3_bind_int(stmt, 56, state.politicsTier2);
        sqlite3_bind_int(stmt, 57, state.politicsTier3);
        sqlite3_bind_int(stmt, 58, state.politicsTier4);
        sqlite3_bind_int(stmt, 59, state.foreignTradeCount);
        sqlite3_bind_int(stmt, 60, state.militaryPolicy);
        sqlite3_bind_int(stmt, 61, state.roadLevel);
        sqlite3_bind_double(stmt, 62, state.starvationSeconds);
        sqlite3_bind_int(stmt, 63, state.policy);
        sqlite3_bind_int64(stmt, 64, state.lastSavedAt);
        sqlite3_bind_int(stmt, 65, state.wallLevel);
        sqlite3_bind_double(stmt, 66, state.salt);
        sqlite3_bind_int(stmt, 67, state.saltworksLevel);
        sqlite3_bind_int(stmt, 68, state.saltTech);
        sqlite3_bind_int(stmt, 69, state.bankingTech);
        sqlite3_bind_int(stmt, 70, state.politicsTier5);
        sqlite3_bind_double(stmt, 71, state.cloth);
        sqlite3_bind_int(stmt, 72, state.textileLevel);
        sqlite3_bind_int(stmt, 73, state.textileTech);
        sqlite3_bind_int(stmt, 74, state.politicsTier6);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to execute save query.");
        }
        sqlite3_finalize(stmt);
    }

    int createCity(const std::string& name, const GameState& initial, int gridX, int gridY) {
        int nextId = 1;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "SELECT IFNULL(MAX(id),0) + 1 FROM city_meta;", -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare city id query.");
        }
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            nextId = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db_, "INSERT INTO city_meta(id, name, grid_x, grid_y) VALUES(?, ?, ?, ?);", -1, &stmt,
                               nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare city meta insert.");
        }
        sqlite3_bind_int(stmt, 1, nextId);
        sqlite3_bind_text(stmt, 2, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 3, gridX);
        sqlite3_bind_int(stmt, 4, gridY);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error("Failed to insert city meta.");
        }
        sqlite3_finalize(stmt);

        saveCity(nextId, initial);
        return nextId;
    }

    Totals aggregateTotals() {
        Totals t;
        const char* sql =
            "SELECT "
            "IFNULL(SUM(gold),0), IFNULL(SUM(food),0), IFNULL(SUM(science),0), "
            "IFNULL(SUM(wood),0), IFNULL(SUM(stone),0), IFNULL(SUM(culture),0), "
            "IFNULL(SUM(metal),0), IFNULL(SUM(faith),0), IFNULL(SUM(cloth),0), IFNULL(SUM(population),0), "
            "COUNT(*) "
            "FROM city_state;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare totals query.");
        }
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            t.gold = sqlite3_column_double(stmt, 0);
            t.food = sqlite3_column_double(stmt, 1);
            t.science = sqlite3_column_double(stmt, 2);
            t.wood = sqlite3_column_double(stmt, 3);
            t.stone = sqlite3_column_double(stmt, 4);
            t.culture = sqlite3_column_double(stmt, 5);
            t.metal = sqlite3_column_double(stmt, 6);
            t.faith = sqlite3_column_double(stmt, 7);
            t.cloth = sqlite3_column_double(stmt, 8);
            t.population = sqlite3_column_double(stmt, 9);
            t.cityCount = sqlite3_column_int(stmt, 10);
        }
        sqlite3_finalize(stmt);
        return t;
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

    bool tableExists(const std::string& name) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "SELECT name FROM sqlite_master WHERE type='table' AND name=?;", -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to inspect tables.");
        }
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        const bool exists = (sqlite3_step(stmt) == SQLITE_ROW);
        sqlite3_finalize(stmt);
        return exists;
    }

    int rowCount(const std::string& tableName) {
        std::string sql = "SELECT COUNT(*) FROM " + tableName + ";";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare count query.");
        }
        int count = 0;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
        return count;
    }

    std::unordered_set<std::string> getColumns(const std::string& table) {
        std::unordered_set<std::string> columns;
        std::string sql = "PRAGMA table_info(" + table + ");";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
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

    void createLegacySaveSlot() {
        exec("CREATE TABLE IF NOT EXISTS save_slot ("
             "id INTEGER PRIMARY KEY CHECK(id=1),"
             "gold REAL NOT NULL,"
             "food REAL NOT NULL,"
             "science REAL NOT NULL,"
             "wood REAL NOT NULL DEFAULT 0,"
             "stone REAL NOT NULL DEFAULT 0,"
             "culture REAL NOT NULL DEFAULT 0,"
             "metal REAL NOT NULL DEFAULT 0,"
             "faith REAL NOT NULL DEFAULT 0,"
             "iron REAL NOT NULL DEFAULT 0,"
             "horses REAL NOT NULL DEFAULT 0,"
             "salt REAL NOT NULL DEFAULT 0,"
             "cloth REAL NOT NULL DEFAULT 0,"
             "military_supplies REAL NOT NULL DEFAULT 0,"
             "military_food REAL NOT NULL DEFAULT 0,"
             "population REAL NOT NULL DEFAULT 0,"
             "farmers INTEGER NOT NULL DEFAULT 0,"
             "craftsmen INTEGER NOT NULL DEFAULT 0,"
             "researchers INTEGER NOT NULL DEFAULT 0,"
             "administrators INTEGER NOT NULL DEFAULT 0,"
             "militia INTEGER NOT NULL DEFAULT 0,"
             "swordsmen INTEGER NOT NULL DEFAULT 0,"
             "cavalry INTEGER NOT NULL DEFAULT 0,"
             "archers INTEGER NOT NULL DEFAULT 0,"
             "pikemen INTEGER NOT NULL DEFAULT 0,"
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
             "foundry_level INTEGER NOT NULL DEFAULT 0,"
             "shrine_level INTEGER NOT NULL DEFAULT 0,"
             "saltworks_level INTEGER NOT NULL DEFAULT 0,"
             "textile_level INTEGER NOT NULL DEFAULT 0,"
             "agriculture_tech INTEGER NOT NULL,"
             "industry_tech INTEGER NOT NULL,"
             "governance_tech INTEGER NOT NULL,"
             "education_tech INTEGER NOT NULL DEFAULT 0,"
             "commerce_tech INTEGER NOT NULL DEFAULT 0,"
             "sanitation_tech INTEGER NOT NULL DEFAULT 0,"
             "urban_planning_tech INTEGER NOT NULL DEFAULT 0,"
             "civil_service_tech INTEGER NOT NULL DEFAULT 0,"
             "culture_tech INTEGER NOT NULL DEFAULT 0,"
             "metallurgy_tech INTEGER NOT NULL DEFAULT 0,"
             "theology_tech INTEGER NOT NULL DEFAULT 0,"
             "engineering_tech INTEGER NOT NULL DEFAULT 0,"
             "navigation_tech INTEGER NOT NULL DEFAULT 0,"
             "philosophy_tech INTEGER NOT NULL DEFAULT 0,"
             "logistics_tech INTEGER NOT NULL DEFAULT 0,"
             "salt_tech INTEGER NOT NULL DEFAULT 0,"
             "banking_tech INTEGER NOT NULL DEFAULT 0,"
             "textile_tech INTEGER NOT NULL DEFAULT 0,"
             "military_tech INTEGER NOT NULL DEFAULT 0,"
             "cavalry_tech INTEGER NOT NULL DEFAULT 0,"
             "armor_tech INTEGER NOT NULL DEFAULT 0,"
             "siege_tech INTEGER NOT NULL DEFAULT 0,"
             "archery_tech INTEGER NOT NULL DEFAULT 0,"
             "pike_tech INTEGER NOT NULL DEFAULT 0,"
             "politics_tier1 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier2 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier3 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier4 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier5 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier6 INTEGER NOT NULL DEFAULT 0,"
             "foreign_trade_count INTEGER NOT NULL DEFAULT 0,"
             "military_policy INTEGER NOT NULL DEFAULT 0,"
             "road_level INTEGER NOT NULL DEFAULT 0,"
             "starvation_seconds REAL NOT NULL DEFAULT 0,"
             "policy INTEGER NOT NULL,"
             "last_saved_at INTEGER NOT NULL,"
             "wall_level INTEGER NOT NULL DEFAULT 0"
             ");");
    }

    void createCityTables() {
        exec("CREATE TABLE IF NOT EXISTS city_state ("
             "id INTEGER PRIMARY KEY,"
             "gold REAL NOT NULL,"
             "food REAL NOT NULL,"
             "science REAL NOT NULL,"
             "wood REAL NOT NULL DEFAULT 0,"
             "stone REAL NOT NULL DEFAULT 0,"
             "culture REAL NOT NULL DEFAULT 0,"
             "metal REAL NOT NULL DEFAULT 0,"
             "faith REAL NOT NULL DEFAULT 0,"
             "iron REAL NOT NULL DEFAULT 0,"
             "horses REAL NOT NULL DEFAULT 0,"
             "salt REAL NOT NULL DEFAULT 0,"
             "cloth REAL NOT NULL DEFAULT 0,"
             "military_supplies REAL NOT NULL DEFAULT 0,"
             "military_food REAL NOT NULL DEFAULT 0,"
             "population REAL NOT NULL DEFAULT 0,"
             "farmers INTEGER NOT NULL DEFAULT 0,"
             "craftsmen INTEGER NOT NULL DEFAULT 0,"
             "researchers INTEGER NOT NULL DEFAULT 0,"
             "administrators INTEGER NOT NULL DEFAULT 0,"
             "militia INTEGER NOT NULL DEFAULT 0,"
             "swordsmen INTEGER NOT NULL DEFAULT 0,"
             "cavalry INTEGER NOT NULL DEFAULT 0,"
             "archers INTEGER NOT NULL DEFAULT 0,"
             "pikemen INTEGER NOT NULL DEFAULT 0,"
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
             "foundry_level INTEGER NOT NULL DEFAULT 0,"
             "shrine_level INTEGER NOT NULL DEFAULT 0,"
             "saltworks_level INTEGER NOT NULL DEFAULT 0,"
             "textile_level INTEGER NOT NULL DEFAULT 0,"
             "agriculture_tech INTEGER NOT NULL,"
             "industry_tech INTEGER NOT NULL,"
             "governance_tech INTEGER NOT NULL,"
             "education_tech INTEGER NOT NULL DEFAULT 0,"
             "commerce_tech INTEGER NOT NULL DEFAULT 0,"
             "sanitation_tech INTEGER NOT NULL DEFAULT 0,"
             "urban_planning_tech INTEGER NOT NULL DEFAULT 0,"
             "civil_service_tech INTEGER NOT NULL DEFAULT 0,"
             "culture_tech INTEGER NOT NULL DEFAULT 0,"
             "metallurgy_tech INTEGER NOT NULL DEFAULT 0,"
             "theology_tech INTEGER NOT NULL DEFAULT 0,"
             "engineering_tech INTEGER NOT NULL DEFAULT 0,"
             "navigation_tech INTEGER NOT NULL DEFAULT 0,"
             "philosophy_tech INTEGER NOT NULL DEFAULT 0,"
             "logistics_tech INTEGER NOT NULL DEFAULT 0,"
             "salt_tech INTEGER NOT NULL DEFAULT 0,"
             "banking_tech INTEGER NOT NULL DEFAULT 0,"
             "textile_tech INTEGER NOT NULL DEFAULT 0,"
             "military_tech INTEGER NOT NULL DEFAULT 0,"
             "cavalry_tech INTEGER NOT NULL DEFAULT 0,"
             "armor_tech INTEGER NOT NULL DEFAULT 0,"
             "siege_tech INTEGER NOT NULL DEFAULT 0,"
             "archery_tech INTEGER NOT NULL DEFAULT 0,"
             "pike_tech INTEGER NOT NULL DEFAULT 0,"
             "politics_tier1 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier2 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier3 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier4 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier5 INTEGER NOT NULL DEFAULT 0,"
             "politics_tier6 INTEGER NOT NULL DEFAULT 0,"
             "foreign_trade_count INTEGER NOT NULL DEFAULT 0,"
             "military_policy INTEGER NOT NULL DEFAULT 0,"
             "road_level INTEGER NOT NULL DEFAULT 0,"
             "starvation_seconds REAL NOT NULL DEFAULT 0,"
             "policy INTEGER NOT NULL,"
             "last_saved_at INTEGER NOT NULL,"
             "wall_level INTEGER NOT NULL DEFAULT 0"
             ");");
        exec("CREATE TABLE IF NOT EXISTS city_meta ("
             "id INTEGER PRIMARY KEY,"
             "name TEXT NOT NULL,"
             "grid_x INTEGER NOT NULL DEFAULT 0,"
             "grid_y INTEGER NOT NULL DEFAULT 0"
             ");");
        exec("CREATE TABLE IF NOT EXISTS game_meta ("
             "key TEXT PRIMARY KEY,"
             "value TEXT NOT NULL"
             ");");
    }

    void migrateLegacySchema() {
        auto ensureColumn = [&](const std::string& table, const std::string& name, const std::string& typeAndDefault) {
            const auto columns = getColumns(table);
            if (columns.find(name) == columns.end()) {
                // SQLite doesn't support transactions for ALTER TABLE in all contexts, but this is fine for schema changes.
                exec("ALTER TABLE " + table + " ADD COLUMN " + name + " " + typeAndDefault + ";");
            }
        };

        if (tableExists("save_slot")) {
            ensureColumn("save_slot", "population", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "wood", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "stone", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "culture", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "metal", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "faith", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "iron", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "horses", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "salt", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "cloth", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "farmers", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "craftsmen", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "researchers", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "administrators", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "militia", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "swordsmen", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "cavalry", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "archers", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "pikemen", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "market_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "housing_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "university_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "granary_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "lumberyard_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "quarry_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "theater_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "foundry_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "shrine_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "saltworks_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "textile_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "education_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "commerce_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "sanitation_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "urban_planning_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "civil_service_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "culture_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "metallurgy_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "theology_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "engineering_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "navigation_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "philosophy_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "logistics_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "salt_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "banking_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "textile_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "military_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "cavalry_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "armor_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "siege_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "archery_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "pike_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "politics_tier1", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "politics_tier2", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "politics_tier3", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "politics_tier4", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "politics_tier5", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "politics_tier6", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "foreign_trade_count", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "military_policy", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "road_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "starvation_seconds", "REAL NOT NULL DEFAULT 0");
            ensureColumn("save_slot", "wall_level", "INTEGER NOT NULL DEFAULT 0");
        }

        if (tableExists("city_state")) {
            ensureColumn("city_state", "population", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "wood", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "stone", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "culture", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "metal", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "faith", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "iron", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "horses", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "salt", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "cloth", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "farmers", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "craftsmen", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "researchers", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "administrators", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "militia", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "swordsmen", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "cavalry", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "archers", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "pikemen", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "market_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "housing_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "university_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "granary_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "lumberyard_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "quarry_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "theater_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "foundry_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "shrine_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "saltworks_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "textile_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "education_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "commerce_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "sanitation_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "urban_planning_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "civil_service_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "culture_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "metallurgy_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "theology_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "engineering_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "navigation_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "philosophy_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "logistics_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "salt_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "banking_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "textile_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "military_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "cavalry_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "armor_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "siege_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "archery_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "pike_tech", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "politics_tier1", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "politics_tier2", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "politics_tier3", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "politics_tier4", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "politics_tier5", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "politics_tier6", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "foreign_trade_count", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "military_policy", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "road_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_state", "starvation_seconds", "REAL NOT NULL DEFAULT 0");
            ensureColumn("city_state", "wall_level", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_meta", "grid_x", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_meta", "grid_y", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_meta", "grid_x", "INTEGER NOT NULL DEFAULT 0");
            ensureColumn("city_meta", "grid_y", "INTEGER NOT NULL DEFAULT 0");
        }
    }

    std::string getMetaValue(const std::string& key) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, "SELECT value FROM game_meta WHERE key=?;", -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare meta read.");
        }
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        std::string value;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* text = sqlite3_column_text(stmt, 0);
            if (text != nullptr) value = reinterpret_cast<const char*>(text);
        }
        sqlite3_finalize(stmt);
        return value;
    }

    void seedIfEmpty() {
        if (rowCount("city_state") == 0) {
            if (tableExists("save_slot") && rowCount("save_slot") > 0) {
                exec("INSERT INTO city_state("
                     "id, gold, food, science, wood, stone, culture, metal, faith, "
                     "iron, horses, population, "
                     "farmers, craftsmen, researchers, administrators, militia, swordsmen, cavalry, archers, pikemen, "
                     "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, foundry_level, shrine_level, "
                     "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, metallurgy_tech, theology_tech, "
                     "engineering_tech, navigation_tech, philosophy_tech, logistics_tech, "
                     "military_tech, cavalry_tech, armor_tech, siege_tech, archery_tech, pike_tech, "
                     "politics_tier1, politics_tier2, politics_tier3, politics_tier4, "
                     "foreign_trade_count, "
                     "military_policy, road_level, "
                     "starvation_seconds, policy, last_saved_at, wall_level"
                     ") SELECT "
                     "id, gold, food, science, wood, stone, culture, metal, faith, "
                     "iron, horses, population, "
                     "farmers, craftsmen, researchers, administrators, militia, swordsmen, cavalry, archers, pikemen, "
                     "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, foundry_level, shrine_level, "
                     "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, metallurgy_tech, theology_tech, "
                     "engineering_tech, navigation_tech, philosophy_tech, logistics_tech, "
                     "military_tech, cavalry_tech, armor_tech, siege_tech, archery_tech, pike_tech, "
                     "politics_tier1, politics_tier2, politics_tier3, politics_tier4, "
                     "foreign_trade_count, "
                     "military_policy, road_level, "
                     "starvation_seconds, policy, last_saved_at, wall_level "
                     "FROM save_slot WHERE id=1;");
            }
        }

        if (rowCount("city_state") == 0) {
            exec("INSERT INTO city_state("
                 "id, gold, food, science, wood, stone, culture, metal, faith, "
                 "iron, horses, population, "
                 "farmers, craftsmen, researchers, administrators, militia, swordsmen, cavalry, archers, pikemen, "
                 "farm_level, workshop_level, academy_level, market_level, housing_level, university_level, granary_level, lumberyard_level, quarry_level, theater_level, foundry_level, shrine_level, "
                 "agriculture_tech, industry_tech, governance_tech, education_tech, commerce_tech, sanitation_tech, urban_planning_tech, civil_service_tech, culture_tech, metallurgy_tech, theology_tech, "
                 "engineering_tech, navigation_tech, philosophy_tech, logistics_tech, "
                 "military_tech, cavalry_tech, armor_tech, siege_tech, archery_tech, pike_tech, "
                 "politics_tier1, politics_tier2, politics_tier3, politics_tier4, "
                 "foreign_trade_count, "
                 "military_policy, road_level, "
                 "starvation_seconds, policy, last_saved_at"
                 ") VALUES ("
                 "1, 0, 0, 0, 0, 0, 0, 0, 0, 0, "
                 "0, 0, 0, "
                 "0, 0, 0, 0, 0, 0, 0, 0, 0, "
                 "0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "
                 "0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "
                 "0, 0, 0, 0, 0, 0, "
                 "0, 0, 0, 0, "
                 "0, 0, 0, 0, "
                 "0, "
                 "0, 0, "
                 "0, 0, CAST(strftime('%s','now') AS INTEGER)"
                 ");");
        }

        exec("INSERT OR IGNORE INTO city_meta(id, name, grid_x, grid_y) VALUES (1, '首都', 25, 15);");

        if (getMetaValue("active_city_id").empty()) {
            setActiveCityId(1);
        }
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

static bool canResearchCrafts(const GameState& s) { return s.agricultureTech > 0; }
static bool canResearchMasonry(const GameState& s) { return s.industryTech > 0; }
static bool canResearchEducation(const GameState& s) { return s.agricultureTech > 0; }
static bool canResearchCommerce(const GameState& s) { return s.industryTech > 0; }
static bool canResearchUrbanPlanning(const GameState& s) { return s.governanceTech > 0 && s.educationTech > 0; }
static bool canResearchCivilService(const GameState& s) { return s.urbanPlanningTech > 0 && s.commerceTech > 0; }
static bool canResearchCulture(const GameState& s) { return s.educationTech > 0; }
static bool canResearchPublicHealth(const GameState& s) { return s.civilServiceTech > 0 && s.cultureTech > 0; }
static bool canResearchMetallurgy(const GameState& s) { return s.governanceTech > 0; }
static bool canResearchTheology(const GameState& s) { return s.cultureTech > 0; }
static bool canResearchEngineering(const GameState& s) { return s.metallurgyTech > 0; }
static bool canResearchNavigation(const GameState& s) { return s.commerceTech > 0 && s.urbanPlanningTech > 0; }
static bool canResearchPhilosophy(const GameState& s) { return s.cultureTech > 0 && s.educationTech > 0; }
static bool canResearchLogistics(const GameState& s) { return s.engineeringTech > 0 && s.commerceTech > 0; }
static bool canResearchSaltTech(const GameState& s) { return s.metallurgyTech > 0 || s.governanceTech > 0; }
static bool canResearchBankingTech(const GameState& s) { return s.commerceTech > 0 && s.philosophyTech > 0; }
static bool canResearchTextileTech(const GameState& s) { return s.industryTech > 0 && s.cultureTech > 0; }
static bool canResearchMilitary(const GameState& s) { return s.governanceTech > 0 && s.educationTech > 0; }
static bool canResearchCavalry(const GameState& s) { return s.militaryTech > 0 && s.horses > 50.0; }
static bool canResearchArmor(const GameState& s) { return s.metallurgyTech > 0 && s.engineeringTech > 0; }
static bool canResearchSiege(const GameState& s) { return s.militaryTech > 0 && s.engineeringTech > 0; }
static bool canResearchArchery(const GameState& s) { return s.militaryTech > 0; }
static bool canResearchPike(const GameState& s) { return s.militaryTech > 0 && s.metallurgyTech > 0; }

static bool unlockedFarm(const GameState& s) { return s.agricultureTech > 0; }
static bool unlockedWorkshop(const GameState& s) { return s.industryTech > 0; }
static bool unlockedAcademy(const GameState& s) { return s.educationTech > 0; }
static bool unlockedGranary(const GameState& s) { return s.agricultureTech > 0; }
static bool unlockedLumberyard(const GameState& s) { return s.industryTech > 0; }
static bool unlockedQuarry(const GameState& s) { return s.governanceTech > 0; }
static bool unlockedMarket(const GameState& s) { return s.commerceTech > 0; }
static bool unlockedUniversity(const GameState& s) { return s.urbanPlanningTech > 0; }
static bool unlockedTheater(const GameState& s) { return s.cultureTech > 0; }
static bool unlockedFoundry(const GameState& s) { return s.metallurgyTech > 0; }
static bool unlockedShrine(const GameState& s) { return s.theologyTech > 0; }
static bool unlockedSaltworks(const GameState& s) { return s.saltTech > 0; }
static bool unlockedTextile(const GameState& s) { return s.textileTech > 0; }

static int totalTechDone(const GameState& s) {
    return s.agricultureTech + s.industryTech + s.governanceTech + s.educationTech + s.commerceTech +
           s.sanitationTech + s.urbanPlanningTech + s.civilServiceTech + s.cultureTech + s.metallurgyTech +
           s.theologyTech + s.engineeringTech + s.navigationTech + s.philosophyTech + s.logisticsTech +
           s.saltTech + s.bankingTech + s.textileTech +
           s.militaryTech + s.cavalryTech + s.armorTech + s.siegeTech + s.archeryTech + s.pikeTech;
}

static double techInflation(const GameState& s) {
    return std::pow(1.32, totalTechDone(s));
}

static int totalPoliticsDone(const GameState& s) {
    return (s.politicsTier1 != 0) + (s.politicsTier2 != 0) + (s.politicsTier3 != 0) +
           (s.politicsTier4 != 0) + (s.politicsTier5 != 0) + (s.politicsTier6 != 0);
}

static double politicsInflation(const GameState& s) {
    return std::pow(1.28, totalPoliticsDone(s));
}

enum class TradeCommodity {
    Food = 1,
    Wood = 2,
    Stone = 3,
    Metal = 4,
    Salt = 5,
    Cloth = 6,
    Population = 7,
};

static const char* tradeCommodityName(TradeCommodity c) {
    switch (c) {
    case TradeCommodity::Food: return "粮食";
    case TradeCommodity::Wood: return "木材";
    case TradeCommodity::Stone: return "石材";
    case TradeCommodity::Metal: return "金属";
    case TradeCommodity::Salt: return "盐";
    case TradeCommodity::Cloth: return "布";
    case TradeCommodity::Population: return "人口";
    }
    return "未知";
}

static double tradeBasePriceGoldPerUnit(TradeCommodity c) {
    // Base exchange values in gold per unit (before spreads/inflation).
    switch (c) {
    case TradeCommodity::Food: return 0.28;
    case TradeCommodity::Wood: return 0.85;
    case TradeCommodity::Stone: return 0.95;
    case TradeCommodity::Metal: return 1.80;
    case TradeCommodity::Salt: return 1.10;
    case TradeCommodity::Cloth: return 1.25;
    case TradeCommodity::Population: return 6.00;
    }
    return 1.0;
}

static double foreignTradeInflation(const GameState& s) {
    // Each deal slightly worsens terms. Small exponent so it doesn't blow up.
    return std::pow(1.015, std::max(0, s.foreignTradeCount));
}

static bool foreignTradeEnabledByPolitics(const GameState& s) {
    // Autarky conflicts with foreign trade.
    return s.politicsTier2 != 2;
}

enum class TransferResource {
    Food = 1,
    Wood = 2,
    Stone = 3,
    Metal = 4,
    Science = 5,
    Culture = 6,
    Salt = 7,
    Population = 8,
    Militia = 9,
    Swordsmen = 10,
    Cavalry = 11,
    Archers = 12,
    Pikemen = 13,
    Cloth = 14,
};

static const char* transferResourceName(TransferResource r) {
    switch (r) {
    case TransferResource::Food: return "粮食";
    case TransferResource::Wood: return "木材";
    case TransferResource::Stone: return "石材";
    case TransferResource::Metal: return "金属";
    case TransferResource::Science: return "科技点";
    case TransferResource::Culture: return "文化";
    case TransferResource::Salt: return "盐";
    case TransferResource::Population: return "人口";
    case TransferResource::Militia: return "民兵";
    case TransferResource::Swordsmen: return "剑兵";
    case TransferResource::Cavalry: return "骑兵";
    case TransferResource::Archers: return "弓兵";
    case TransferResource::Pikemen: return "枪兵";
    case TransferResource::Cloth: return "布";
    }
    return "未知";
}

struct WeatherEffect {
    double food = 1.0;
    double gold = 1.0;
    double science = 1.0;
    double wood = 1.0;
    double stone = 1.0;
    double culture = 1.0;
    double metal = 1.0;
    double faith = 1.0;
    double iron = 1.0;
    double horses = 1.0;
    double foodConsumption = 1.0;
};

static WeatherEffect weatherEffect(WeatherType w) {
    WeatherEffect e;
    switch (w) {
    case WeatherType::Sunny:
        e.food = 1.10; e.wood = 1.05; break;
    case WeatherType::Rain:
        e.food = 1.08; e.wood = 0.98; e.stone = 0.98; e.horses = 1.05; break;
    case WeatherType::Storm:
        e.food = 0.95; e.wood = 0.85; e.stone = 0.90; e.gold = 0.90; e.culture = 0.95; break;
    case WeatherType::Drought:
        e.food = 0.75; e.horses = 0.85; e.wood = 0.95; e.foodConsumption = 1.10; break;
    case WeatherType::Snow:
        e.food = 0.80; e.wood = 0.90; e.stone = 0.95; e.faith = 1.05; e.foodConsumption = 1.08; break;
    case WeatherType::Clear:
    default:
        break;
    }
    return e;
}

static double calculateHappiness(const GameState& s, bool atWarAny, WeatherType w) {
    double h = 70.0;
    const double popPenalty = std::min(25.0, s.population / 800.0 * 25.0);
    h -= popPenalty;
    const double faithBonus = std::min(15.0, s.faith / 5000.0 * 15.0);
    h += faithBonus;
    const double saltBonus = std::min(6.0, s.salt / 2000.0 * 6.0);
    h += saltBonus;
    const double safetyBonus = std::min(20.0, static_cast<double>(s.wallLevel) * 3.0);
    h += safetyBonus;
    if (atWarAny) h -= 12.0;
    switch (w) {
    case WeatherType::Sunny: h += 6.0; break;
    case WeatherType::Clear: h += 2.0; break;
    case WeatherType::Rain: h += 1.0; break;
    case WeatherType::Storm: h -= 8.0; break;
    case WeatherType::Drought: h -= 12.0; break;
    case WeatherType::Snow: h -= 6.0; break;
    }
    return std::clamp(h, 0.0, 100.0);
}

static Rates calculateRates(const GameState& s, WeatherType w, double happinessFactor) {
    Rates r;
    const WeatherEffect e = weatherEffect(w);
    const double foodProd = (s.farmLevel * 1.7 + s.granaryLevel * 0.9 + s.farmers * 0.92) * e.food;
    const double goldProd = (s.workshopLevel * 1.6 + s.marketLevel * 2.2 + s.craftsmen * 1.02 + s.administrators * 0.45) * e.gold;
    const double sciProd = (s.academyLevel * 1.15 + s.universityLevel * 2.5 + s.researchers * 1.28 + s.administrators * 0.22) * e.science;
    const double woodProd = (s.lumberyardLevel * 1.5 + s.craftsmen * 0.35) * e.wood;
    const double stoneProd = (s.quarryLevel * 1.3 + s.craftsmen * 0.22) * e.stone;
    const double cultureProd = (s.theaterLevel * 1.5 + s.administrators * 0.40 + s.researchers * 0.10) * e.culture;
    const double metalProd = (s.foundryLevel * 1.2 + s.craftsmen * 0.18) * e.metal;
    const double faithProd = (s.shrineLevel * 1.1 + s.administrators * 0.10) * e.faith;
    const double ironProd = (s.quarryLevel * 0.6 + s.craftsmen * 0.12) * e.iron;
    const double horsesProd = (s.farmLevel * 0.4 + s.farmers * 0.05) * e.horses;
    const double saltProd = (s.saltworksLevel * 1.2 + s.craftsmen * 0.15);
    const double clothProd = (s.textileLevel * 0.9 + s.craftsmen * 0.12);

    double foodCostPerPop = 0.28 - (s.sanitationTech > 0 ? 0.04 : 0.0);
    if (s.logisticsTech > 0) foodCostPerPop -= 0.03;
    foodCostPerPop = std::max(0.08, foodCostPerPop);
    const double foodConsumption = s.population * foodCostPerPop * e.foodConsumption;

    r.foodPerSec = foodProd - foodConsumption;
    r.goldPerSec = goldProd;
    r.sciencePerSec = sciProd;
    r.woodPerSec = woodProd;
    r.stonePerSec = stoneProd;
    r.culturePerSec = cultureProd;
    r.metalPerSec = metalProd;
    r.faithPerSec = faithProd;
    r.ironPerSec = ironProd;
    r.horsesPerSec = horsesProd;
    r.saltPerSec = saltProd;
    r.clothPerSec = clothProd;

    if (s.agricultureTech > 0) r.foodPerSec *= 1.15;
    if (s.industryTech > 0) {
        r.goldPerSec *= 1.10;
        r.woodPerSec *= 1.15;
    }
    if (s.governanceTech > 0) r.stonePerSec *= 1.20;
    if (s.metallurgyTech > 0) r.metalPerSec *= 1.35;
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
    if (s.theologyTech > 0) {
        r.faithPerSec *= 1.40;
        r.culturePerSec *= 1.10;
    }
    if (s.engineeringTech > 0) {
        r.stonePerSec *= 1.10;
        r.metalPerSec *= 1.10;
        r.ironPerSec *= 1.10;
    }
    if (s.navigationTech > 0) {
        r.goldPerSec *= 1.12;
        r.foodPerSec *= 1.05;
    }
    if (s.philosophyTech > 0) {
        r.culturePerSec *= 1.15;
        r.sciencePerSec *= 1.08;
    }
    if (s.logisticsTech > 0) {
        r.woodPerSec *= 1.08;
        r.stonePerSec *= 1.08;
    }
    if (s.saltTech > 0) {
        r.saltPerSec *= 1.25;
    }
    if (s.textileTech > 0) {
        r.clothPerSec *= 1.30;
        r.culturePerSec *= 1.04;
    }
    if (s.bankingTech > 0) {
        r.goldPerSec *= 1.08;
    }
    if (s.cavalryTech > 0) {
        r.horsesPerSec *= 1.15;
    }
    if (s.armorTech > 0) {
        r.ironPerSec *= 1.10;
    }
    if (s.pikeTech > 0) {
        r.ironPerSec *= 1.05;
    }

    const double govBonus = 1.0 + 0.02 * s.administrators;
    r.foodPerSec *= govBonus;
    r.goldPerSec *= govBonus;
    r.sciencePerSec *= govBonus;
    r.woodPerSec *= govBonus;
    r.stonePerSec *= govBonus;
    r.culturePerSec *= govBonus;
    r.metalPerSec *= govBonus;
    r.faithPerSec *= govBonus;
    r.ironPerSec *= govBonus;
    r.horsesPerSec *= govBonus;
    r.saltPerSec *= govBonus;
    r.clothPerSec *= govBonus;

    // Politics tree: mutually exclusive per tier.
    if (s.politicsTier1 == 1) {          // 自治
        r.culturePerSec *= 1.15;
        r.sciencePerSec *= 1.05;
        r.goldPerSec *= 0.95;
    } else if (s.politicsTier1 == 2) {   // 集权
        r.goldPerSec *= 1.08;
        r.stonePerSec *= 1.10;
        r.metalPerSec *= 1.08;
        r.culturePerSec *= 0.95;
    }
    if (s.politicsTier1 == 1) { // 自治 -> 议会制/城邦联盟
        if (s.politicsTier2 == 1) { // 议会制
            r.culturePerSec *= 1.12;
            r.sciencePerSec *= 1.06;
            r.goldPerSec *= 0.96;
        } else if (s.politicsTier2 == 2) { // 城邦联盟
            r.foodPerSec *= 1.08;
            r.culturePerSec *= 1.08;
            r.goldPerSec *= 0.94;
        }
    } else if (s.politicsTier1 == 2) { // 集权 -> 官僚扩张/工程国家
        if (s.politicsTier2 == 1) { // 官僚扩张
            r.goldPerSec *= 1.10;
            r.stonePerSec *= 1.08;
            r.culturePerSec *= 0.94;
        } else if (s.politicsTier2 == 2) { // 工程国家
            r.woodPerSec *= 1.08;
            r.metalPerSec *= 1.12;
            r.goldPerSec *= 0.94;
        }
    }
    if (s.politicsTier2 == 1) { // 学术优先/法典化 或 中央法度/财税改革
        if (s.politicsTier3 == 1) { // 学术优先
            r.sciencePerSec *= 1.18;
            r.culturePerSec *= 1.06;
            r.goldPerSec *= 0.95;
        } else if (s.politicsTier3 == 2) { // 法典化
            r.culturePerSec *= 1.15;
            r.goldPerSec *= 1.06;
            r.sciencePerSec *= 0.94;
        }
    } else if (s.politicsTier2 == 2) { // 宗族自治/理性治理 或 工业动员/技术官僚
        if (s.politicsTier3 == 1) { // 宗族自治
            r.faithPerSec *= 1.20;
            r.culturePerSec *= 1.08;
            r.sciencePerSec *= 0.94;
        } else if (s.politicsTier3 == 2) { // 理性治理
            r.sciencePerSec *= 1.12;
            r.goldPerSec *= 1.06;
            r.faithPerSec *= 0.90;
        }
    }
    if (s.politicsTier3 == 1) { // 协同改革/管制改革
        if (s.politicsTier4 == 1) { // 协同改革
            r.sciencePerSec *= 1.10;
            r.culturePerSec *= 1.06;
            r.goldPerSec *= 0.96;
        } else if (s.politicsTier4 == 2) { // 管制改革
            r.goldPerSec *= 1.10;
            r.stonePerSec *= 1.08;
            r.culturePerSec *= 0.92;
        }
    } else if (s.politicsTier3 == 2) { // 信仰整合/世俗转型
        if (s.politicsTier4 == 1) { // 信仰整合
            r.faithPerSec *= 1.20;
            r.culturePerSec *= 1.10;
            r.sciencePerSec *= 0.94;
        } else if (s.politicsTier4 == 2) { // 世俗转型
            r.sciencePerSec *= 1.12;
            r.culturePerSec *= 1.08;
            r.faithPerSec *= 0.88;
        }
    }
    if (s.politicsTier5 == 1) { // 制度定型/文化复兴
        r.culturePerSec *= 1.12;
        r.sciencePerSec *= 1.06;
        r.goldPerSec *= 0.96;
    } else if (s.politicsTier5 == 2) { // 军政合一/信仰整合
        r.goldPerSec *= 1.10;
        r.metalPerSec *= 1.08;
        r.culturePerSec *= 0.94;
        if (s.politicsTier4 == 2) {
            r.faithPerSec *= 1.12;
        }
    }
    if (s.politicsTier6 == 1) { // 文化兴盛/行会自治
        r.culturePerSec *= 1.08;
        r.clothPerSec *= 1.15;
    } else if (s.politicsTier6 == 2) { // 军需优先/强制征收
        r.goldPerSec *= 1.06;
        r.metalPerSec *= 1.05;
        r.clothPerSec *= 0.92;
    }

    // Legacy policy (old combo): only apply if player has not started the politics tree.
    if (totalPoliticsDone(s) == 0) {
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
    }

    if (s.militaryPolicy == 1) { // 军国
        r.culturePerSec *= 0.95;
    } else if (s.militaryPolicy == 2) { // 民生
        r.foodPerSec *= 1.10;
    }

    // --- Soldier Upkeep ---
    // 民兵: 1粮/min, 0.5金/min (每秒 /60.0)
    const double baseFoodUpkeepPerSec = 1.0 / 60.0;
    const double baseGoldUpkeepPerSec = 0.5 / 60.0;

    const double totalFoodUpkeep = (
        s.militia * baseFoodUpkeepPerSec * 1.0 +
        s.swordsmen * baseFoodUpkeepPerSec * 1.8 +
        s.cavalry * baseFoodUpkeepPerSec * 2.5 +
        s.archers * baseFoodUpkeepPerSec * 1.6 +
        s.pikemen * baseFoodUpkeepPerSec * 1.7
    );

    const double totalGoldUpkeep = (
        s.militia * baseGoldUpkeepPerSec * 1.0 +
        s.swordsmen * baseGoldUpkeepPerSec * 1.8 +
        s.cavalry * baseGoldUpkeepPerSec * 2.5 +
        s.archers * baseGoldUpkeepPerSec * 1.6 +
        s.pikemen * baseGoldUpkeepPerSec * 1.7
    );

    r.foodPerSec -= totalFoodUpkeep;
    r.goldPerSec -= totalGoldUpkeep;

    r.foodPerSec *= happinessFactor;
    r.goldPerSec *= happinessFactor;
    r.sciencePerSec *= happinessFactor;
    r.woodPerSec *= happinessFactor;
    r.stonePerSec *= happinessFactor;
    r.culturePerSec *= happinessFactor;
    r.metalPerSec *= happinessFactor;
    r.faithPerSec *= happinessFactor;
    r.ironPerSec *= happinessFactor;
    r.horsesPerSec *= happinessFactor;
    r.saltPerSec *= happinessFactor;
    r.clothPerSec *= happinessFactor;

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
    r.populationPerSec *= happinessFactor;
    return r;
}

static void clampState(GameState& s) {
    s.gold = std::max(0.0, s.gold);
    s.food = std::max(0.0, s.food);
    s.science = std::max(0.0, s.science);
    s.wood = std::max(0.0, s.wood);
    s.stone = std::max(0.0, s.stone);
    s.culture = std::max(0.0, s.culture);
    s.metal = std::max(0.0, s.metal);
    s.faith = std::max(0.0, s.faith);
    s.iron = std::max(0.0, s.iron);
    s.horses = std::max(0.0, s.horses);
    s.salt = std::max(0.0, s.salt);
    s.cloth = std::max(0.0, s.cloth);
    s.starvationSeconds = std::clamp(s.starvationSeconds, 0.0, 60.0);
    s.population = std::clamp(s.population, 0.0, static_cast<double>(housingCapacity(s)));
    s.politicsTier1 = std::clamp(s.politicsTier1, 0, 2);
    s.politicsTier2 = std::clamp(s.politicsTier2, 0, 2);
    s.politicsTier3 = std::clamp(s.politicsTier3, 0, 2);
    s.politicsTier4 = std::clamp(s.politicsTier4, 0, 2);
    s.politicsTier5 = std::clamp(s.politicsTier5, 0, 2);
    s.politicsTier6 = std::clamp(s.politicsTier6, 0, 2);
    s.foreignTradeCount = std::max(0, s.foreignTradeCount);
    s.militia = std::max(0, s.militia);
    s.swordsmen = std::max(0, s.swordsmen);
    s.cavalry = std::max(0, s.cavalry);
    s.archers = std::max(0, s.archers);
    s.pikemen = std::max(0, s.pikemen);
    s.militaryPolicy = std::clamp(s.militaryPolicy, 0, 2);
    s.roadLevel = std::max(0, s.roadLevel);
    normalizeJobs(s);
}

static void advanceTime(GameState& s, std::int64_t sec, WeatherType w, double happinessFactor) {
    if (sec <= 0) return;
    const Rates r = calculateRates(s, w, happinessFactor);
    const double dt = static_cast<double>(sec);
    const double foodAtStart = s.food;
    s.gold += r.goldPerSec * dt;
    s.food += r.foodPerSec * dt;
    s.science += r.sciencePerSec * dt;
    s.wood += r.woodPerSec * dt;
    s.stone += r.stonePerSec * dt;
    s.culture += r.culturePerSec * dt;
    s.metal += r.metalPerSec * dt;
    s.faith += r.faithPerSec * dt;
    s.iron += r.ironPerSec * dt;
    s.horses += r.horsesPerSec * dt;
    s.salt += r.saltPerSec * dt;
    s.cloth += r.clothPerSec * dt;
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

static bool checkVictoryTotals(const Database::Totals& t) {
    return t.cityCount >= 100 &&
           t.gold >= 10'000'000.0 && t.science >= 3'000'000.0 && t.food >= 6'000'000.0 && t.population >= 150'000.0 &&
           t.wood >= 2'000'000.0 && t.stone >= 1'800'000.0 && t.culture >= 1'500'000.0 &&
           t.metal >= 1'200'000.0 && t.faith >= 1'000'000.0 && t.cloth >= 900'000.0;
}

static double buildingCost(double base, double growth, int level) { return base * std::pow(growth, std::max(0, level)); }

struct AiCity {
    QString name;
    int x = 0;
    int y = 0;
    int defense = 120;
    bool alive = true;
    int gridX = 0;
    int gridY = 0;
    double gold = 0.0;
    double food = 0.0;
    double wood = 0.0;
    double stone = 0.0;
    double metal = 0.0;
    double iron = 0.0;
    double horses = 0.0;
    double culture = 0.0;
};

struct AiFaction {
    QString name;
    int relation = 0;
    bool atWar = false;
    QVector<AiCity> cities;
    int militia = 60;
    int swordsmen = 20;
    int cavalry = 10;
    int archers = 15;
    int pikemen = 12;
    double gold = 2000.0;
    double food = 2000.0;
    double wood = 1200.0;
    double stone = 800.0;
    double metal = 600.0;
    double iron = 400.0;
    double horses = 300.0;
    double population = 1200.0;
    qint64 lastSpyTime = 0;
    QString lastSpyInfo = "尚无情报";
};

class NegotiationDialog : public QDialog {
public:
    enum Mode { Peace, Trade };

    NegotiationDialog(QWidget* parent, Mode mode, GameState& playerState, AiFaction& aiFaction,
                      const std::vector<Database::CityInfo>& playerCities, double playerPower, double aiPower)
        : QDialog(parent), mode_(mode), playerState_(playerState), aiFaction_(aiFaction),
          playerCities_(playerCities), playerPower_(playerPower), aiPower_(aiPower) {
        
        setWindowTitle(mode == Peace ? "和平谈判" : "贸易交换");
        resize(800, 600);
        auto* layout = new QVBoxLayout(this);

        auto* h = new QHBoxLayout();
        auto* left = new QGroupBox("我方提出 (付出)");
        auto* right = new QGroupBox("对方条件 (获得)");
        auto* lLayout = new QFormLayout(left);
        auto* rLayout = new QFormLayout(right);

        pGoldLabel_ = new QLabel("金币");
        pFoodLabel_ = new QLabel("粮食");
        pWoodLabel_ = new QLabel("木材");
        pStoneLabel_ = new QLabel("石材");
        pMetalLabel_ = new QLabel("金属");
        pIronLabel_ = new QLabel("铁矿");
        pHorsesLabel_ = new QLabel("战马");
        pPopLabel_ = new QLabel("人口");
        pGold_ = new QSpinBox(); pGold_->setRange(0, 999999); pGold_->setValue(0);
        pFood_ = new QSpinBox(); pFood_->setRange(0, 999999);
        pWood_ = new QSpinBox(); pWood_->setRange(0, 999999);
        pStone_ = new QSpinBox(); pStone_->setRange(0, 999999);
        pMetal_ = new QSpinBox(); pMetal_->setRange(0, 999999);
        pIron_ = new QSpinBox(); pIron_->setRange(0, 999999);
        pHorses_ = new QSpinBox(); pHorses_->setRange(0, 999999);
        pPop_ = new QSpinBox(); pPop_->setRange(0, 999999);
        lLayout->addRow(pGoldLabel_, pGold_);
        lLayout->addRow(pFoodLabel_, pFood_);
        lLayout->addRow(pWoodLabel_, pWood_);
        lLayout->addRow(pStoneLabel_, pStone_);
        lLayout->addRow(pMetalLabel_, pMetal_);
        lLayout->addRow(pIronLabel_, pIron_);
        lLayout->addRow(pHorsesLabel_, pHorses_);
        lLayout->addRow(pPopLabel_, pPop_);

        aGoldLabel_ = new QLabel("金币");
        aFoodLabel_ = new QLabel("粮食");
        aWoodLabel_ = new QLabel("木材");
        aStoneLabel_ = new QLabel("石材");
        aMetalLabel_ = new QLabel("金属");
        aIronLabel_ = new QLabel("铁矿");
        aHorsesLabel_ = new QLabel("战马");
        aPopLabel_ = new QLabel("人口");
        aGold_ = new QSpinBox(); aGold_->setRange(0, 999999); aGold_->setValue(0);
        aFood_ = new QSpinBox(); aFood_->setRange(0, 999999);
        aWood_ = new QSpinBox(); aWood_->setRange(0, 999999);
        aStone_ = new QSpinBox(); aStone_->setRange(0, 999999);
        aMetal_ = new QSpinBox(); aMetal_->setRange(0, 999999);
        aIron_ = new QSpinBox(); aIron_->setRange(0, 999999);
        aHorses_ = new QSpinBox(); aHorses_->setRange(0, 999999);
        aPop_ = new QSpinBox(); aPop_->setRange(0, 999999);
        rLayout->addRow(aGoldLabel_, aGold_);
        rLayout->addRow(aFoodLabel_, aFood_);
        rLayout->addRow(aWoodLabel_, aWood_);
        rLayout->addRow(aStoneLabel_, aStone_);
        rLayout->addRow(aMetalLabel_, aMetal_);
        rLayout->addRow(aIronLabel_, aIron_);
        rLayout->addRow(aHorsesLabel_, aHorses_);
        rLayout->addRow(aPopLabel_, aPop_);

        const bool metalUnlocked = (playerState_.metallurgyTech > 0 || playerState_.foundryLevel > 0);
        const bool ironUnlocked = (playerState_.metallurgyTech > 0 || playerState_.foundryLevel > 0 || playerState_.armorTech > 0);
        const bool horsesUnlocked = (playerState_.cavalryTech > 0 || playerState_.farmLevel > 0);

        auto setRowVisible = [](QLabel* label, QSpinBox* spin, bool visible) {
            if (label) label->setVisible(visible);
            if (spin) spin->setVisible(visible);
        };
        setRowVisible(pMetalLabel_, pMetal_, metalUnlocked);
        setRowVisible(aMetalLabel_, aMetal_, metalUnlocked);
        setRowVisible(pIronLabel_, pIron_, ironUnlocked);
        setRowVisible(aIronLabel_, aIron_, ironUnlocked);
        setRowVisible(pHorsesLabel_, pHorses_, horsesUnlocked);
        setRowVisible(aHorsesLabel_, aHorses_, horsesUnlocked);
        setRowVisible(pPopLabel_, pPop_, true);
        setRowVisible(aPopLabel_, aPop_, true);
        // salt is not in negotiation yet (intentional)

        if (mode_ == Peace) {
            pCitiesList_ = new QListWidget();
            pCitiesList_->setSelectionMode(QAbstractItemView::NoSelection);
            for (const auto& c : playerCities_) {
                auto* item = new QListWidgetItem(QString::fromStdString(c.name));
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(Qt::Unchecked);
                pCitiesList_->addItem(item);
            }
            lLayout->addRow("割让城市(勾选)", pCitiesList_);

            aCitiesList_ = new QListWidget();
            aCitiesList_->setSelectionMode(QAbstractItemView::NoSelection);
            for (const auto& c : aiFaction_.cities) {
                if (!c.alive) continue;
                auto* item = new QListWidgetItem(c.name);
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(Qt::Unchecked);
                aCitiesList_->addItem(item);
            }
            rLayout->addRow("索取城市(勾选)", aCitiesList_);
        }

        h->addWidget(left);
        h->addWidget(right);
        layout->addLayout(h);

        log_ = new QLabel("谈判开始。请提出你的条件。");
        log_->setWordWrap(true);
        log_->setStyleSheet("font-weight: bold; color: blue;");
        layout->addWidget(log_);

        auto* btns = new QHBoxLayout();
        proposeBtn_ = new QPushButton("提出条件");
        acceptBtn_ = new QPushButton("接受对方条件");
        acceptBtn_->setEnabled(false);
        cancelBtn_ = new QPushButton("取消/结束");
        btns->addWidget(proposeBtn_);
        btns->addWidget(acceptBtn_);
        btns->addWidget(cancelBtn_);
        layout->addLayout(btns);

        connect(proposeBtn_, &QPushButton::clicked, this, &NegotiationDialog::onPropose);
        connect(acceptBtn_, &QPushButton::clicked, this, &NegotiationDialog::accept);
        connect(cancelBtn_, &QPushButton::clicked, this, &NegotiationDialog::reject);
    }

    bool success() const { return success_; }

    // Getters for final agreed terms to apply outside
    double getPGold() const { return pGold_->value(); }
    double getPFood() const { return pFood_->value(); }
    double getPWood() const { return pWood_->value(); }
    double getPStone() const { return pStone_->value(); }
    double getPMetal() const { return pMetal_->value(); }
    double getPIron() const { return pIron_->value(); }
    double getPHorses() const { return pHorses_->value(); }
    double getPPop() const { return pPop_->value(); }
    double getAGold() const { return aGold_->value(); }
    double getAFood() const { return aFood_->value(); }
    double getAWood() const { return aWood_->value(); }
    double getAStone() const { return aStone_->value(); }
    double getAMetal() const { return aMetal_->value(); }
    double getAIron() const { return aIron_->value(); }
    double getAHorses() const { return aHorses_->value(); }
    double getAPop() const { return aPop_->value(); }
    std::vector<QString> getPCities() const {
        std::vector<QString> res;
        if (pCitiesList_) res = checkedNames(pCitiesList_);
        return res;
    }
    std::vector<QString> getACities() const {
        std::vector<QString> res;
        if (aCitiesList_) res = checkedNames(aCitiesList_);
        return res;
    }

private:
    Mode mode_;
    GameState& playerState_;
    AiFaction& aiFaction_;
    std::vector<Database::CityInfo> playerCities_;
    double playerPower_;
    double aiPower_;
    int turns_ = 0;
    bool success_ = false;
    double lastOfferDiff_ = -1e18;
    double concession_ = 0.0;

    QLabel *pGoldLabel_, *pFoodLabel_, *pWoodLabel_, *pStoneLabel_, *pMetalLabel_, *pIronLabel_, *pHorsesLabel_, *pPopLabel_;
    QLabel *aGoldLabel_, *aFoodLabel_, *aWoodLabel_, *aStoneLabel_, *aMetalLabel_, *aIronLabel_, *aHorsesLabel_, *aPopLabel_;
    QSpinBox *pGold_, *pFood_, *pWood_, *pStone_, *pMetal_, *pIron_, *pHorses_, *pPop_;
    QSpinBox *aGold_, *aFood_, *aWood_, *aStone_, *aMetal_, *aIron_, *aHorses_, *aPop_;
    QListWidget *pCitiesList_ = nullptr, *aCitiesList_ = nullptr;
    QLabel* log_;
    QPushButton *proposeBtn_, *acceptBtn_, *cancelBtn_;

    void onPropose() {
        turns_++;
        if (turns_ > 10) {
            log_->setText("谈判破裂：超过10轮协商。");
            proposeBtn_->setEnabled(false);
            acceptBtn_->setEnabled(false);
            return;
        }

        // Check reserves
        if (pGold_->value() > playerState_.gold || pFood_->value() > playerState_.food ||
            pWood_->value() > playerState_.wood || pStone_->value() > playerState_.stone ||
            pMetal_->value() > playerState_.metal || pIron_->value() > playerState_.iron ||
            pHorses_->value() > playerState_.horses || pPop_->value() > playerState_.population) {
            log_->setText("我方资源不足，无法提出此条件。");
            return;
        }
        if (aGold_->value() > aiFaction_.gold || aFood_->value() > aiFaction_.food ||
            aWood_->value() > aiFaction_.wood || aStone_->value() > aiFaction_.stone ||
            aMetal_->value() > aiFaction_.metal || aIron_->value() > aiFaction_.iron ||
            aHorses_->value() > aiFaction_.horses || aPop_->value() > aiFaction_.population) {
            log_->setText("对方资源不足，无法满足此要求。");
            return;
        }

        double pVal = pGold_->value() + pFood_->value() * 0.5 + pWood_->value() * 0.8 + pStone_->value() * 0.9 +
                      pMetal_->value() * 1.5 + pIron_->value() * 1.6 + pHorses_->value() * 1.4 + pPop_->value() * 5.0;
        double aVal = aGold_->value() + aFood_->value() * 0.5 + aWood_->value() * 0.8 + aStone_->value() * 0.9 +
                      aMetal_->value() * 1.5 + aIron_->value() * 1.6 + aHorses_->value() * 1.4 + aPop_->value() * 5.0;

        if (mode_ == Peace) {
            if (pCitiesList_) pVal += checkedCount(pCitiesList_) * 5000.0;
            if (aCitiesList_) aVal += checkedCount(aCitiesList_) * 5000.0;
        }

        double requiredSurplus = 0.0;
        if (mode_ == Trade) {
            requiredSurplus = aVal * 0.1; // AI wants 10% profit
        } else {
            // Peace: depends on power
            double ratio = playerPower_ / (aiPower_ + 1.0);
            if (ratio > 1.5) requiredSurplus = -2000.0; // AI willing to pay tribute
            else if (ratio < 0.8) requiredSurplus = 2000.0; // AI demands tribute
            else requiredSurplus = 0.0;
        }

        double diff = pVal - aVal;
        if (diff > lastOfferDiff_ + 1.0) {
            const double improvement = diff - lastOfferDiff_;
            // When player keeps improving the offer, AI gradually concedes.
            concession_ += std::min(800.0, improvement * 0.25);
            lastOfferDiff_ = diff;
        }
        const double maxConcession = (mode_ == Trade) ? 2500.0 : 3500.0;
        concession_ = std::clamp(concession_, 0.0, maxConcession);
        requiredSurplus -= concession_;
        if (mode_ == Trade) requiredSurplus = std::max(requiredSurplus, -1200.0);
        if (diff >= requiredSurplus) {
            log_->setText(QString("对方同意了你的提案！(第%1轮)").arg(turns_));
            success_ = true;
            accept();
        } else {
            // Counter offer
            double needed = requiredSurplus - diff;
            // Simple AI: Ask for more gold
            int askGold = static_cast<int>(std::max(0.0, needed));
            if (askGold > 0) {
                pGold_->setValue(std::min((double)pGold_->maximum(), pGold_->value() + (double)askGold));
                log_->setText(QString("对方拒绝并提出反方案：需增加 %1 金币 (第%2轮)").arg(askGold).arg(turns_));
            } else {
                // If needed < 0, it means user offered too little, AI reduces its offer? 
                // Actually logic above: pVal - aVal >= required. If fail, pVal too low or aVal too high.
                // AI demands more from player.
                log_->setText(QString("对方拒绝了提案，要求更优厚的条件。(第%1轮)").arg(turns_));
            }
            acceptBtn_->setEnabled(true); // Allow player to accept AI's modified numbers
            success_ = true; // Mark as potential success if accepted now
        }
    }

    int checkedCount(QListWidget* list) const {
        if (!list) return 0;
        int count = 0;
        for (int i = 0; i < list->count(); ++i) {
            auto* item = list->item(i);
            if (item && item->checkState() == Qt::Checked) count++;
        }
        return count;
    }

    std::vector<QString> checkedNames(QListWidget* list) const {
        std::vector<QString> res;
        if (!list) return res;
        for (int i = 0; i < list->count(); ++i) {
            auto* item = list->item(i);
            if (item && item->checkState() == Qt::Checked) res.push_back(item->text());
        }
        return res;
    }
};

class MultiTransferDialog : public QDialog {
public:
    MultiTransferDialog(QWidget* parent, const std::vector<TransferResource>& resources)
        : QDialog(parent), resources_(resources) {
        setWindowTitle("组合运输");
        resize(520, 420);
        auto* layout = new QVBoxLayout(this);
        auto* grid = new QGridLayout();
        int row = 0;
        for (const auto& r : resources_) {
            auto* label = new QLabel(transferResourceName(r));
            auto* spin = new QSpinBox();
            spin->setRange(0, 999999);
            grid->addWidget(label, row, 0);
            grid->addWidget(spin, row, 1);
            items_.push_back({r, spin});
            row++;
        }
        layout->addLayout(grid);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(btns, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(btns);
    }

    std::vector<std::pair<TransferResource, int>> items() const {
        std::vector<std::pair<TransferResource, int>> res;
        for (const auto& it : items_) {
            const int amount = it.spin->value();
            if (amount > 0) res.emplace_back(it.res, amount);
        }
        return res;
    }

private:
    struct Entry {
        TransferResource res;
        QSpinBox* spin = nullptr;
    };
    std::vector<TransferResource> resources_;
    std::vector<Entry> items_;
};

class CivilizationWindow : public QMainWindow {
public:
    CivilizationWindow() : db_(resolveDatabasePath().toStdString()) {
        setWindowTitle("文明经营 (Qt)");
        resize(1180, 760);

        currentCityId_ = db_.activeCityId();
        if (!db_.loadCity(currentCityId_, state_)) {
            state_.lastSavedAt = nowEpochSec();
            db_.saveCity(currentCityId_, state_);
        } else {
            // 离线不增减资源：不进行离线时间推进（避免离线期间资源增加/减少）
            state_.lastSavedAt = nowEpochSec();
            db_.saveCity(currentCityId_, state_);
        }
        currentCityName_ = db_.cityName(currentCityId_);
        clampState(state_);
        loadMap();
        loadEventQueue();
        loadRoadLinks();
        loadWeather();
        const int cityIdx = cityIndexById(currentCityId_);
        if (cityIdx != -1) {
            currentCityCoords_.setX(cities_[cityIdx].gridX);
            currentCityCoords_.setY(cities_[cityIdx].gridY);
        }

        auto* content = new QWidget();
        auto* root = new QHBoxLayout(content);

        auto* left = new QVBoxLayout();
        auto* right = new QVBoxLayout();

        auto* leftTabs = new QTabWidget();
        auto* cityTab = new QWidget();
        auto* militaryTab = new QWidget();
        auto* diploTab = new QWidget();

        auto* cityBox = new QGroupBox("城市");
        auto* cityLayout = new QGridLayout(cityBox);
        cityCombo_ = new QComboBox();
        createCityBtn_ = new QPushButton("新建城市");
        renameCityBtn_ = new QPushButton("重命名城市");
        cityCostLabel_ = new QLabel();
        cityCostLabel_->setWordWrap(true);
        cityLayout->addWidget(new QLabel("当前城市"), 0, 0);
        cityLayout->addWidget(cityCombo_, 0, 1, 1, 2);
        cityLayout->addWidget(renameCityBtn_, 1, 0);
        cityLayout->addWidget(createCityBtn_, 1, 1);
        cityLayout->addWidget(cityCostLabel_, 1, 2);
        auto* cityTabLayout = new QVBoxLayout(cityTab);
        cityTabLayout->addWidget(cityBox);


        auto* transferBox = new QGroupBox("城市运输");
        auto* transferLayout = new QGridLayout(transferBox);
        transferCityCombo_ = new QComboBox();
        transferCommodityCombo_ = new QComboBox();
        transferCommodityCombo_->addItem("粮食", static_cast<int>(TransferResource::Food));
        transferCommodityCombo_->addItem("木材", static_cast<int>(TransferResource::Wood));
        transferCommodityCombo_->addItem("石材", static_cast<int>(TransferResource::Stone));
        transferCommodityCombo_->addItem("金属", static_cast<int>(TransferResource::Metal));
        transferCommodityCombo_->addItem("科技点", static_cast<int>(TransferResource::Science));
        transferCommodityCombo_->addItem("文化", static_cast<int>(TransferResource::Culture));
        transferCommodityCombo_->addItem("盐", static_cast<int>(TransferResource::Salt));
        transferCommodityCombo_->addItem("布", static_cast<int>(TransferResource::Cloth));
        transferCommodityCombo_->addItem("人口", static_cast<int>(TransferResource::Population));
        transferCommodityCombo_->addItem("民兵", static_cast<int>(TransferResource::Militia));
        transferCommodityCombo_->addItem("剑兵", static_cast<int>(TransferResource::Swordsmen));
        transferCommodityCombo_->addItem("骑兵", static_cast<int>(TransferResource::Cavalry));
        transferCommodityCombo_->addItem("弓兵", static_cast<int>(TransferResource::Archers));
        transferCommodityCombo_->addItem("枪兵", static_cast<int>(TransferResource::Pikemen));
        transferAmountSpin_ = new QSpinBox();
        transferAmountSpin_->setRange(1, 999999);
        transferAmountSpin_->setValue(50);
        transferCostLabel_ = new QLabel();
        transferCostLabel_->setWordWrap(true);
        transferBtn_ = new QPushButton("支付运费并运输");
        multiTransferBtn_ = new QPushButton("组合运输");
        transferLayout->addWidget(new QLabel("目标城市"), 0, 0);
        transferLayout->addWidget(transferCityCombo_, 0, 1, 1, 2);
        transferLayout->addWidget(new QLabel("资源"), 1, 0);
        transferLayout->addWidget(transferCommodityCombo_, 1, 1, 1, 2);
        transferLayout->addWidget(new QLabel("数量"), 2, 0);
        transferLayout->addWidget(transferAmountSpin_, 2, 1, 1, 2);
        transferLayout->addWidget(transferCostLabel_, 3, 0, 1, 3);
        transferLayout->addWidget(transferBtn_, 4, 2);
        transferLayout->addWidget(multiTransferBtn_, 4, 1);
        cityTabLayout->addWidget(transferBox);

        auto* diploBox = new QGroupBox("外交");
        auto* diploLayout = new QGridLayout(diploBox);
        diploFactionCombo_ = new QComboBox();
        diploStatusLabel_ = new QLabel();
        diploStatusLabel_->setWordWrap(true);
        diploBribeBtn_ = new QPushButton("买通");
        diploDeclareBtn_ = new QPushButton("宣战");
        diploMarriageBtn_ = new QPushButton("和亲");
        diploNegotiateBtn_ = new QPushButton("谈判");
        diploTradeBtn_ = new QPushButton("贸易");
        diploAidBtn_ = new QPushButton("援助");
        diploSpyBtn_ = new QPushButton("间谍");
        diploDemandBtn_ = new QPushButton("索贡");
        diploLayout->addWidget(new QLabel("势力"), 0, 0);
        diploLayout->addWidget(diploFactionCombo_, 0, 1, 1, 2);
        diploLayout->addWidget(diploStatusLabel_, 1, 0, 1, 3);
        diploLayout->addWidget(diploBribeBtn_, 2, 0);
        diploLayout->addWidget(diploMarriageBtn_, 2, 1);
        diploLayout->addWidget(diploNegotiateBtn_, 2, 2);
        diploLayout->addWidget(diploTradeBtn_, 3, 0);
        diploLayout->addWidget(diploDeclareBtn_, 3, 1);
        diploLayout->addWidget(diploAidBtn_, 4, 0);
        diploLayout->addWidget(diploSpyBtn_, 4, 1);
        diploLayout->addWidget(diploDemandBtn_, 4, 2);
        auto* diploTabLayout = new QVBoxLayout(diploTab);
        diploTabLayout->addWidget(diploBox);

        auto* intelBox = new QGroupBox("情报网络");
        auto* intelLayout = new QVBoxLayout(intelBox);
        intelTable_ = new QTableWidget();
        intelTable_->setColumnCount(3);
        intelTable_->setHorizontalHeaderLabels({"势力", "时间", "情报摘要"});
        intelTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        intelTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        intelTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        intelLayout->addWidget(intelTable_);
        diploTabLayout->addWidget(intelBox);
        diploTabLayout->addStretch();

        auto* militaryPolicyBox = new QGroupBox("军事政策");
        auto* militaryPolicyLayout = new QHBoxLayout(militaryPolicyBox);
        militaryPolicyCombo_ = new QComboBox();
        militaryPolicyCombo_->addItem("平衡", 0);
        militaryPolicyCombo_->addItem("军国", 1);
        militaryPolicyCombo_->addItem("民生", 2);
        militaryPolicyLayout->addWidget(militaryPolicyCombo_);
        auto* militaryTabLayout = new QVBoxLayout(militaryTab);
        militaryTabLayout->addWidget(militaryPolicyBox);


        auto* trainBox = new QGroupBox("训练");
        auto* trainLayout = new QGridLayout(trainBox);
        recruitSpin_ = new QSpinBox();
        recruitSpin_->setRange(1, 99999);
        recruitSpin_->setValue(10);
        trainSwordSpin_ = new QSpinBox();
        trainSwordSpin_->setRange(1, 99999);
        trainSwordSpin_->setValue(5);
        trainCavSpin_ = new QSpinBox();
        trainCavSpin_->setRange(1, 99999);
        trainCavSpin_->setValue(5);
        trainArcherSpin_ = new QSpinBox();
        trainArcherSpin_->setRange(1, 99999);
        trainArcherSpin_->setValue(5);
        trainPikeSpin_ = new QSpinBox();
        trainPikeSpin_->setRange(1, 99999);
        trainPikeSpin_->setValue(5);
        recruitBtn_ = new QPushButton("招募民兵");
        trainSwordBtn_ = new QPushButton("训练剑兵");
        trainCavBtn_ = new QPushButton("训练骑兵");
        trainArcherBtn_ = new QPushButton("训练弓兵");
        trainPikeBtn_ = new QPushButton("训练枪兵");
        trainLayout->addWidget(new QLabel("招募数量"), 0, 0);
        trainLayout->addWidget(recruitSpin_, 0, 1);
        trainLayout->addWidget(recruitBtn_, 0, 2);
        trainLayout->addWidget(new QLabel("剑兵数量"), 1, 0);
        trainLayout->addWidget(trainSwordSpin_, 1, 1);
        trainLayout->addWidget(trainSwordBtn_, 1, 2);
        trainLayout->addWidget(new QLabel("骑兵数量"), 2, 0);
        trainLayout->addWidget(trainCavSpin_, 2, 1);
        trainLayout->addWidget(trainCavBtn_, 2, 2);
        trainLayout->addWidget(new QLabel("弓兵数量"), 3, 0);
        trainLayout->addWidget(trainArcherSpin_, 3, 1);
        trainLayout->addWidget(trainArcherBtn_, 3, 2);
        trainLayout->addWidget(new QLabel("枪兵数量"), 4, 0);
        trainLayout->addWidget(trainPikeSpin_, 4, 1);
        trainLayout->addWidget(trainPikeBtn_, 4, 2);
        militaryTabLayout->addWidget(trainBox);

        recruitBtn_->setToolTip("花费: 3.2金, 1粮 / 每单位");
        trainSwordBtn_->setToolTip("花费: 6.5金, 1.2铁 / 每单位 (从民兵)");
        trainCavBtn_->setToolTip("花费: 9.8金, 1马 / 每单位 (从民兵)");
        trainArcherBtn_->setToolTip("花费: 5.4金, 0.8木 / 每单位 (从民兵)");
        trainPikeBtn_->setToolTip("花费: 7.6金, 1.1铁 / 每单位 (从民兵)");
        auto* battleBox = new QGroupBox("军事行动");
        auto* battleLayout = new QGridLayout(battleBox);
        battleFactionCombo_ = new QComboBox();
        raidBtn_ = new QPushButton("出征: 抢劫");
        siegeBtn_ = new QPushButton("出征: 攻城");
        marchMilitiaSpin_ = new QSpinBox(); marchMilitiaSpin_->setRange(0, 99999);
        marchSwordSpin_ = new QSpinBox(); marchSwordSpin_->setRange(0, 99999);
        marchCavSpin_ = new QSpinBox(); marchCavSpin_->setRange(0, 99999);
        marchArcherSpin_ = new QSpinBox(); marchArcherSpin_->setRange(0, 99999);
        marchPikeSpin_ = new QSpinBox(); marchPikeSpin_->setRange(0, 99999);
        battleLayout->addWidget(new QLabel("目标势力"), 0, 0);
        battleLayout->addWidget(battleFactionCombo_, 0, 1, 1, 2);
        battleLayout->addWidget(new QLabel("民兵"), 1, 0);
        battleLayout->addWidget(marchMilitiaSpin_, 1, 1, 1, 2);
        battleLayout->addWidget(new QLabel("剑兵"), 2, 0);
        battleLayout->addWidget(marchSwordSpin_, 2, 1, 1, 2);
        battleLayout->addWidget(new QLabel("骑兵"), 3, 0);
        battleLayout->addWidget(marchCavSpin_, 3, 1, 1, 2);
        battleLayout->addWidget(new QLabel("弓兵"), 4, 0);
        battleLayout->addWidget(marchArcherSpin_, 4, 1, 1, 2);
        battleLayout->addWidget(new QLabel("枪兵"), 5, 0);
        battleLayout->addWidget(marchPikeSpin_, 5, 1, 1, 2);
        battleLayout->addWidget(raidBtn_, 6, 1);
        battleLayout->addWidget(siegeBtn_, 6, 2);
        militaryTabLayout->addWidget(battleBox);

        auto* simBox = new QGroupBox("攻城模拟器");
        auto* simLayout = new QGridLayout(simBox);
        simOurMilitiaSpin_ = new QSpinBox(); simOurMilitiaSpin_->setRange(0, 999999);
        simOurSwordSpin_ = new QSpinBox(); simOurSwordSpin_->setRange(0, 999999);
        simOurCavSpin_ = new QSpinBox(); simOurCavSpin_->setRange(0, 999999);
        simOurArcherSpin_ = new QSpinBox(); simOurArcherSpin_->setRange(0, 999999);
        simOurPikeSpin_ = new QSpinBox(); simOurPikeSpin_->setRange(0, 999999);
        simEnemyMilitiaSpin_ = new QSpinBox(); simEnemyMilitiaSpin_->setRange(0, 999999);
        simEnemySwordSpin_ = new QSpinBox(); simEnemySwordSpin_->setRange(0, 999999);
        simEnemyCavSpin_ = new QSpinBox(); simEnemyCavSpin_->setRange(0, 999999);
        simEnemyArcherSpin_ = new QSpinBox(); simEnemyArcherSpin_->setRange(0, 999999);
        simEnemyPikeSpin_ = new QSpinBox(); simEnemyPikeSpin_->setRange(0, 999999);
        simDefenseSpin_ = new QSpinBox(); simDefenseSpin_->setRange(0, 999999);
        simDefenseSpin_->setValue(150);
        simBtn_ = new QPushButton("模拟结果");
        simResultLabel_ = new QLabel();
        simResultLabel_->setWordWrap(true);
        simLayout->addWidget(new QLabel("兵种"), 0, 0);
        simLayout->addWidget(new QLabel("我方"), 0, 1);
        simLayout->addWidget(new QLabel("敌方"), 0, 2);
        simLayout->addWidget(new QLabel("民兵"), 1, 0);
        simLayout->addWidget(simOurMilitiaSpin_, 1, 1);
        simLayout->addWidget(simEnemyMilitiaSpin_, 1, 2);
        simLayout->addWidget(new QLabel("剑兵"), 2, 0);
        simLayout->addWidget(simOurSwordSpin_, 2, 1);
        simLayout->addWidget(simEnemySwordSpin_, 2, 2);
        simLayout->addWidget(new QLabel("骑兵"), 3, 0);
        simLayout->addWidget(simOurCavSpin_, 3, 1);
        simLayout->addWidget(simEnemyCavSpin_, 3, 2);
        simLayout->addWidget(new QLabel("弓兵"), 4, 0);
        simLayout->addWidget(simOurArcherSpin_, 4, 1);
        simLayout->addWidget(simEnemyArcherSpin_, 4, 2);
        simLayout->addWidget(new QLabel("枪兵"), 5, 0);
        simLayout->addWidget(simOurPikeSpin_, 5, 1);
        simLayout->addWidget(simEnemyPikeSpin_, 5, 2);
        simLayout->addWidget(new QLabel("城防耐久"), 6, 0);
        simLayout->addWidget(simDefenseSpin_, 6, 1, 1, 2);
        simMoraleSpin_ = new QDoubleSpinBox();
        simMoraleSpin_->setRange(0.1, 5.0);
        simMoraleSpin_->setValue(1.0);
        simMoraleSpin_->setSingleStep(0.1);
        simLayout->addWidget(new QLabel("军心系数"), 7, 0);
        simLayout->addWidget(simMoraleSpin_, 7, 1, 1, 2);
        simLayout->addWidget(simBtn_, 8, 1, 1, 2);
        simLayout->addWidget(simResultLabel_, 9, 0, 1, 3);
        militaryTabLayout->addWidget(simBox);

        auto* statusBox = new QGroupBox("资源与状态");
        auto* statusLayout = new QFormLayout(statusBox);

        goldLabel_ = new QLabel();
        foodLabel_ = new QLabel();
        scienceLabel_ = new QLabel();
        woodLabel_ = new QLabel();
        stoneLabel_ = new QLabel();
        cultureLabel_ = new QLabel();
        metalLabel_ = new QLabel();
        faithLabel_ = new QLabel();
        ironLabel_ = new QLabel();
        horsesLabel_ = new QLabel();
        saltLabel_ = new QLabel();
        clothLabel_ = new QLabel();
        populationLabel_ = new QLabel();
        weatherLabel_ = new QLabel();
        happinessLabel_ = new QLabel();
        ratesLabel_ = new QLabel();
        jobsLabel_ = new QLabel();
        soldiersLabel_ = new QLabel();
        upkeepLabel_ = new QLabel();
        victoryLabel_ = new QLabel();

        statusLayout->addRow("金币", goldLabel_);
        statusLayout->addRow("粮食", foodLabel_);
        statusLayout->addRow("科技点", scienceLabel_);
        statusLayout->addRow("木材", woodLabel_);
        statusLayout->addRow("石材", stoneLabel_);
        statusLayout->addRow("文化", cultureLabel_);
        metalRowLabel_ = new QLabel("金属");
        faithRowLabel_ = new QLabel("信仰");
        ironRowLabel_ = new QLabel("铁矿");
        horsesRowLabel_ = new QLabel("战马");
        saltRowLabel_ = new QLabel("盐");
        clothRowLabel_ = new QLabel("布");
        statusLayout->addRow(metalRowLabel_, metalLabel_);
        statusLayout->addRow(faithRowLabel_, faithLabel_);
        statusLayout->addRow(ironRowLabel_, ironLabel_);
        statusLayout->addRow(horsesRowLabel_, horsesLabel_);
        statusLayout->addRow(saltRowLabel_, saltLabel_);
        statusLayout->addRow(clothRowLabel_, clothLabel_);
        statusLayout->addRow("人口", populationLabel_);
        statusLayout->addRow("天气", weatherLabel_);
        statusLayout->addRow("幸福度", happinessLabel_);
        statusLayout->addRow("每秒变化", ratesLabel_);
        statusLayout->addRow("职业", jobsLabel_);
        statusLayout->addRow("军队", soldiersLabel_);
        statusLayout->addRow("军队维持费", upkeepLabel_);
        statusLayout->addRow("胜利进度", victoryLabel_);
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
        cityTabLayout->addWidget(professionBox);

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

        auto* eventBox = new QGroupBox("进行中的行动");
        auto* eventLayout = new QVBoxLayout(eventBox);
        eventTable_ = new QTableWidget();
        eventTable_->setColumnCount(4);
        eventTable_->setHorizontalHeaderLabels({"类型", "目标", "详情", "剩余时间(s)"});
        eventLayout->addWidget(eventTable_);
        left->addWidget(eventBox);

        auto* politicsBox = new QGroupBox("政治树 (同层互斥, 花费文化点, 有通胀)");
        auto* politicsGrid = new QGridLayout(politicsBox);
        politicsL1_ = new QLabel("第一层");
        politicsGrid->addWidget(politicsL1_, 0, 0);
        politicsT1A_ = new QPushButton("推行: 自治");
        politicsT1B_ = new QPushButton("推行: 集权");
        politicsGrid->addWidget(politicsT1A_, 0, 1);
        politicsGrid->addWidget(politicsT1B_, 0, 2);
        politicsL2_ = new QLabel("第二层");
        politicsGrid->addWidget(politicsL2_, 1, 0);
        politicsT2A_ = new QPushButton("推行: 开放贸易");
        politicsT2B_ = new QPushButton("推行: 自给自足");
        politicsGrid->addWidget(politicsT2A_, 1, 1);
        politicsGrid->addWidget(politicsT2B_, 1, 2);
        politicsL3_ = new QLabel("第三层");
        politicsGrid->addWidget(politicsL3_, 2, 0);
        politicsT3A_ = new QPushButton("推行: 世俗主义");
        politicsT3B_ = new QPushButton("推行: 神权政治");
        politicsGrid->addWidget(politicsT3A_, 2, 1);
        politicsGrid->addWidget(politicsT3B_, 2, 2);
        politicsL4_ = new QLabel("第四层");
        politicsGrid->addWidget(politicsL4_, 3, 0);
        politicsT4A_ = new QPushButton("推行: 改革路径A");
        politicsT4B_ = new QPushButton("推行: 改革路径B");
        politicsGrid->addWidget(politicsT4A_, 3, 1);
        politicsGrid->addWidget(politicsT4B_, 3, 2);
        politicsL5_ = new QLabel("第五层");
        politicsGrid->addWidget(politicsL5_, 4, 0);
        politicsT5A_ = new QPushButton("推行: 终局路线A");
        politicsT5B_ = new QPushButton("推行: 终局路线B");
        politicsGrid->addWidget(politicsT5A_, 4, 1);
        politicsGrid->addWidget(politicsT5B_, 4, 2);
        politicsL6_ = new QLabel("第六层");
        politicsGrid->addWidget(politicsL6_, 5, 0);
        politicsT6A_ = new QPushButton("推行: 终局路线C");
        politicsT6B_ = new QPushButton("推行: 终局路线D");
        politicsGrid->addWidget(politicsT6A_, 5, 1);
        politicsGrid->addWidget(politicsT6B_, 5, 2);
        diploTabLayout->addWidget(politicsBox);

        auto* tradeBox = new QGroupBox("对外贸易");
        auto* tradeLayout = new QGridLayout(tradeBox);
        tradeInfoLabel_ = new QLabel();
        tradeInfoLabel_->setWordWrap(true);
        tradeCommodityCombo_ = new QComboBox();
        tradeCommodityCombo_->addItem("粮食", static_cast<int>(TradeCommodity::Food));
        tradeCommodityCombo_->addItem("木材", static_cast<int>(TradeCommodity::Wood));
        tradeCommodityCombo_->addItem("石材", static_cast<int>(TradeCommodity::Stone));
        tradeCommodityCombo_->addItem("金属", static_cast<int>(TradeCommodity::Metal));
        tradeCommodityCombo_->addItem("盐", static_cast<int>(TradeCommodity::Salt));
        tradeCommodityCombo_->addItem("布", static_cast<int>(TradeCommodity::Cloth));
        tradeCommodityCombo_->addItem("人口", static_cast<int>(TradeCommodity::Population));
        tradeAmountSpin_ = new QSpinBox();
        tradeAmountSpin_->setRange(1, 999999);
        tradeAmountSpin_->setValue(10);
        tradeSellBtn_ = new QPushButton("卖出换金币");
        tradeBuyBtn_ = new QPushButton("用金币购买");
        tradeLayout->addWidget(tradeInfoLabel_, 0, 0, 1, 3);
        tradeLayout->addWidget(new QLabel("商品"), 1, 0);
        tradeLayout->addWidget(tradeCommodityCombo_, 1, 1, 1, 2);
        tradeLayout->addWidget(new QLabel("数量"), 2, 0);
        tradeLayout->addWidget(tradeAmountSpin_, 2, 1, 1, 2);
        tradeLayout->addWidget(tradeSellBtn_, 3, 1);
        tradeLayout->addWidget(tradeBuyBtn_, 3, 2);
        cityTabLayout->addWidget(tradeBox);
        cityTabLayout->addStretch();

        leftTabs->addTab(cityTab, "城市 & 经济");
        leftTabs->addTab(militaryTab, "军事");
        leftTabs->addTab(diploTab, "外交");
        left->addWidget(leftTabs);
        left->addWidget(flowBox);

        auto* mapBox = new QGroupBox("地图");
        auto* mapLayout = new QVBoxLayout(mapBox);
        mapScene_ = new QGraphicsScene(this); // Scene has no parent
        mapScene_->setSceneRect(0, 0, 2000, 1200);
        mapView_ = new QGraphicsView(mapScene_);
        mapView_->setRenderHint(QPainter::Antialiasing);
        mapView_->setMinimumHeight(320);
        mapLayout->addWidget(mapView_);
        auto* roadBar = new QHBoxLayout();
        roadLabel_ = new QLabel();
        roadCityCombo_ = new QComboBox();
        roadBtn_ = new QPushButton("修建道路");
        roadBtn_->setToolTip("花费金币 800 / 木材 500 / 石材 400，在当前城市与目标城市间建立道路");
        roadBar->addWidget(roadLabel_);
        roadBar->addWidget(new QLabel("目标城市"));
        roadBar->addWidget(roadCityCombo_);
        roadBar->addStretch();
        roadBar->addWidget(roadBtn_);
        mapLayout->addLayout(roadBar);
        right->addWidget(mapBox);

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
        foundryBtn_ = addActionButton(buildGrid, 10, "铸造厂", [&](){tryUpgradeCost(state_.foundryLevel, 320, 110, 140, 0, 1.45, "铸造厂");});
        shrineBtn_ = addActionButton(buildGrid, 11, "神庙", [&](){tryUpgradeCost(state_.shrineLevel, 280, 90, 110, 40, 1.43, "神庙");});
        saltworksBtn_ = addActionButton(buildGrid, 12, "盐田", [&](){tryUpgradeCost(state_.saltworksLevel, 210, 65, 40, 0, 1.40, "盐田");});
        textileBtn_ = addActionButton(buildGrid, 13, "纺织坊", [&](){tryUpgradeCost(state_.textileLevel, 240, 85, 60, 0, 1.42, "纺织坊");});
        wallBtn_ = addActionButton(buildGrid, 14, "城墙", [&](){tryUpgradeCost(state_.wallLevel, 150, 0, 100, 0, 1.45, "城墙");});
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
        metallurgyTechBtn_ = addTechNodeButton(techGrid, 9, "冶金术", state_.metallurgyTech, 420, 120, 140, 0, [](const GameState& s){ return canResearchMetallurgy(s); });
        theologyTechBtn_ = addTechNodeButton(techGrid, 10, "神学", state_.theologyTech, 180, 0, 60, 180, [](const GameState& s){ return canResearchTheology(s); });
        engineeringTechBtn_ = addTechNodeButton(techGrid, 11, "工程学", state_.engineeringTech, 520, 140, 160, 0, [](const GameState& s){ return canResearchEngineering(s); });
        navigationTechBtn_ = addTechNodeButton(techGrid, 12, "航运学", state_.navigationTech, 480, 90, 120, 60, [](const GameState& s){ return canResearchNavigation(s); });
        philosophyTechBtn_ = addTechNodeButton(techGrid, 13, "哲学", state_.philosophyTech, 360, 0, 80, 120, [](const GameState& s){ return canResearchPhilosophy(s); });
        logisticsTechBtn_ = addTechNodeButton(techGrid, 14, "物流学", state_.logisticsTech, 620, 160, 180, 100, [](const GameState& s){ return canResearchLogistics(s); });
        militaryTechBtn_ = addTechNodeButton(techGrid, 15, "军事学", state_.militaryTech, 520, 80, 120, 60, [](const GameState& s){ return canResearchMilitary(s); });
        cavalryTechBtn_ = addTechNodeButton(techGrid, 16, "骑兵训练", state_.cavalryTech, 380, 0, 60, 40, [](const GameState& s){ return canResearchCavalry(s); });
        armorTechBtn_ = addTechNodeButton(techGrid, 17, "铸甲术", state_.armorTech, 560, 140, 160, 0, [](const GameState& s){ return canResearchArmor(s); });
        siegeTechBtn_ = addTechNodeButton(techGrid, 18, "攻城术", state_.siegeTech, 680, 160, 200, 0, [](const GameState& s){ return canResearchSiege(s); });
        archeryTechBtn_ = addTechNodeButton(techGrid, 19, "弓术", state_.archeryTech, 420, 120, 60, 0, [](const GameState& s){ return canResearchArchery(s); });
        pikeTechBtn_ = addTechNodeButton(techGrid, 20, "枪阵", state_.pikeTech, 520, 140, 120, 0, [](const GameState& s){ return canResearchPike(s); });
        saltTechBtn_ = addTechNodeButton(techGrid, 21, "制盐术", state_.saltTech, 360, 80, 60, 0, [](const GameState& s){ return canResearchSaltTech(s); });
        bankingTechBtn_ = addTechNodeButton(techGrid, 22, "货币改革", state_.bankingTech, 520, 0, 100, 80, [](const GameState& s){ return canResearchBankingTech(s); });
        textileTechBtn_ = addTechNodeButton(techGrid, 23, "纺织术", state_.textileTech, 420, 90, 80, 0, [](const GameState& s){ return canResearchTextileTech(s); });
        right->addWidget(techBox);

        eventLabel_ = new QLabel();
        right->addWidget(eventLabel_);
        right->addStretch();

        root->addLayout(left, 5);
        root->addLayout(right, 5);
        auto* scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setWidget(content);
        setCentralWidget(scroll);

        connect(gatherFoodBtn_, &QPushButton::clicked, this, [this]() { manualGather(0.0, 1.0, 0.0, 0.0, 0.0, 0.0, "手动采集: 粮食 +1"); });
        connect(gatherGoldBtn_, &QPushButton::clicked, this, [this]() { manualGather(1.0, 0.0, 0.0, 0.0, 0.0, 0.0, "手动采集: 金币 +1"); });
        connect(gatherScienceBtn_, &QPushButton::clicked, this, [this]() { manualGather(0.0, 0.0, 1.0, 0.0, 0.0, 0.0, "手动学习: 科技点 +1"); });
        connect(saveBtn, &QPushButton::clicked, this, [this]() { persist("已保存"); });
        connect(exportBtn, &QPushButton::clicked, this, [this]() { exportSave(); });
        connect(importBtn, &QPushButton::clicked, this, [this]() { importSave(); });
        connect(resetBtn, &QPushButton::clicked, this, [this]() { resetGame(); });
        connect(applyJobBtn, &QPushButton::clicked, this, [this]() { applyJobs(); });

        connect(cityCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
            const int id = cityCombo_->itemData(idx).toInt();
            if (id > 0) switchCity(id);
        });
        connect(createCityBtn_, &QPushButton::clicked, this, [this]() { createCity(); });
        connect(renameCityBtn_, &QPushButton::clicked, this, [this]() { renameCity(); });
        connect(militaryPolicyCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
            state_.militaryPolicy = militaryPolicyCombo_->itemData(idx).toInt();
            refreshUI();
        });
        connect(transferCityCombo_, &QComboBox::currentIndexChanged, this, [this]([[maybe_unused]] int idx) {
            refreshTransferUI();
        });
        connect(transferCommodityCombo_, &QComboBox::currentIndexChanged, this, [this]([[maybe_unused]] int idx) {
            refreshTransferUI();
        });
        connect(transferAmountSpin_, &QSpinBox::valueChanged, this, [this]([[maybe_unused]] int v) {
            refreshTransferUI();
        });
        connect(roadCityCombo_, &QComboBox::currentIndexChanged, this, [this]([[maybe_unused]] int idx) {
            refreshRoadUI();
        });
        connect(transferBtn_, &QPushButton::clicked, this, [this]() {
            doTransfer();
            refreshUI();
        });
        connect(multiTransferBtn_, &QPushButton::clicked, this, [this]() {
            doMultiTransfer();
            refreshUI();
        });

        connect(diploFactionCombo_, &QComboBox::currentIndexChanged, this, [this]([[maybe_unused]] int idx) {
            refreshDiplomacyUI();
        });
        connect(diploBribeBtn_, &QPushButton::clicked, this, [this]() { doBribe(); refreshUI(); });
        connect(diploNegotiateBtn_, &QPushButton::clicked, this, [this]() { doNegotiate(); refreshUI(); });
        connect(diploMarriageBtn_, &QPushButton::clicked, this, [this]() { doMarriage(); refreshUI(); });
        connect(diploTradeBtn_, &QPushButton::clicked, this, [this]() { doTradeDeal(); refreshUI(); });
        connect(diploDeclareBtn_, &QPushButton::clicked, this, [this]() { doDeclareWar(); refreshUI(); });
        connect(diploAidBtn_, &QPushButton::clicked, this, [this]() { doAid(); refreshUI(); });
        connect(diploSpyBtn_, &QPushButton::clicked, this, [this]() { doSpy(); refreshUI(); });
        connect(diploDemandBtn_, &QPushButton::clicked, this, [this]() { doDemandTribute(); refreshUI(); });
        connect(recruitBtn_, &QPushButton::clicked, this, [this]() { doRecruit(); refreshUI(); });
        connect(trainSwordBtn_, &QPushButton::clicked, this, [this]() { doTrainSword(); refreshUI(); });
        connect(trainCavBtn_, &QPushButton::clicked, this, [this]() { doTrainCav(); refreshUI(); });
        connect(trainArcherBtn_, &QPushButton::clicked, this, [this]() { doTrainArcher(); refreshUI(); });
        connect(trainPikeBtn_, &QPushButton::clicked, this, [this]() { doTrainPike(); refreshUI(); });
        connect(raidBtn_, &QPushButton::clicked, this, [this]() { doBattle(false); refreshUI(); });
        connect(siegeBtn_, &QPushButton::clicked, this, [this]() { doBattle(true); refreshUI(); });
        connect(simBtn_, &QPushButton::clicked, this, [this]() { doSimulateSiege(); });
        connect(roadBtn_, &QPushButton::clicked, this, [this]() {
            const QString targetKey = roadCityCombo_ ? roadCityCombo_->currentData().toString() : QString();
            if (targetKey.isEmpty()) {
                showInfo("请选择目标城市修建道路");
                return;
            }
            const std::string src = nodeKeyPlayer(currentCityId_);
            const std::string dst = targetKey.toStdString();
            if (hasRoadNodes(src, dst)) {
                showInfo("道路已存在，无需重复修建");
                return;
            }
            if (targetKey.startsWith("A:")) {
                int fIdx = 0;
                int cIdx = 0;
                if (!parseAiKey(dst, fIdx, cIdx) || fIdx < 0 || fIdx >= aiFactions_.size()) {
                    showInfo("目标城市无效");
                    return;
                }
                if (aiFactions_[fIdx].relation <= 0) {
                    showInfo("关系未达正值，无法与该势力修建道路");
                    return;
                }
            }
            const double goldCost = 800.0;
            const double woodCost = 500.0;
            const double stoneCost = 400.0;
            if (!spendCost(goldCost, 0.0, 0.0, woodCost, stoneCost, 0.0)) {
                showInfo("资源不足，无法修建道路");
                return;
            }
            roadLinks_.insert(roadKeyNodes(src, dst));
            saveRoadLinks();
            showInfo("道路修建成功，城市间运输成本降低");
            refreshRoadUI();
            refreshTransferUI();
        });

        connect(politicsT1A_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(1, 1, 160.0, [](const GameState& s){ return s.governanceTech > 0; }, "自治");
            refreshUI();
        });
        connect(politicsT1B_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(1, 2, 160.0, [](const GameState& s){ return s.governanceTech > 0; }, "集权");
            refreshUI();
        });
        connect(politicsT2A_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(2, 1, 260.0, [](const GameState& s){ return s.politicsTier1 != 0 && s.commerceTech > 0; }, "开放贸易");
            refreshUI();
        });
        connect(politicsT2B_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(2, 2, 260.0, [](const GameState& s){ return s.politicsTier1 != 0 && s.commerceTech > 0; }, "自给自足");
            refreshUI();
        });
        connect(politicsT3A_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(3, 1, 420.0, [](const GameState& s){ return s.politicsTier2 != 0 && s.educationTech > 0; }, "世俗主义");
            refreshUI();
        });
        connect(politicsT3B_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(3, 2, 420.0, [](const GameState& s){ return s.politicsTier2 != 0 && s.theologyTech > 0; }, "神权政治");
            refreshUI();
        });
        connect(politicsT4A_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(4, 1, 620.0, [](const GameState& s){ return s.politicsTier3 != 0; }, "路径A");
            refreshUI();
        });
        connect(politicsT4B_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(4, 2, 620.0, [](const GameState& s){ return s.politicsTier3 != 0; }, "路径B");
            refreshUI();
        });
        connect(politicsT5A_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(5, 1, 820.0, [](const GameState& s){ return s.politicsTier4 != 0; }, "终局路线A");
            refreshUI();
        });
        connect(politicsT5B_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(5, 2, 820.0, [](const GameState& s){ return s.politicsTier4 != 0; }, "终局路线B");
            refreshUI();
        });
        connect(politicsT6A_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(6, 1, 980.0, [](const GameState& s){ return s.politicsTier5 != 0; }, "终局路线C");
            refreshUI();
        });
        connect(politicsT6B_, &QPushButton::clicked, this, [this]() {
            tryAdoptPolitics(6, 2, 980.0, [](const GameState& s){ return s.politicsTier5 != 0; }, "终局路线D");
            refreshUI();
        });

        connect(tradeCommodityCombo_, &QComboBox::currentIndexChanged, this, [this]([[maybe_unused]] int idx) {
            refreshTradeUI();
        });
        connect(tradeSellBtn_, &QPushButton::clicked, this, [this]() {
            doTradeSell();
            refreshUI();
        });
        connect(tradeBuyBtn_, &QPushButton::clicked, this, [this]() {
            doTradeBuy();
            refreshUI();
        });

        timer_ = new QTimer(this);
        connect(timer_, &QTimer::timeout, this, [this]() { stepAndRefresh(1, false); });
        timer_->start(1000);

        reloadCityList();
        loadAiState();
        refreshDiplomacyUI();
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
    std::vector<Database::CityInfo> cities_;
    int currentCityId_ = 1;
    std::string currentCityName_;
    mutable std::mt19937 rng_{static_cast<unsigned int>(std::time(nullptr))};
    QPoint currentCityCoords_;

    const int MAP_WIDTH = 50;
    const int MAP_HEIGHT = 30;
    static constexpr int MAP_TILE_SIZE = 40;

    QVector<AiFaction> aiFactions_;
    int warRaidTimerSec_ = 0;
    std::unordered_set<std::string> roadLinks_;
    WeatherType currentWeather_ = WeatherType::Clear;
    int weatherRemainingSec_ = 0;
    QVector<GameEvent> eventQueue_;
    QVector<QVector<MapTile>> mapGrid_;

    QLabel* goldLabel_ = nullptr;
    QLabel* foodLabel_ = nullptr;
    QLabel* scienceLabel_ = nullptr;
    QLabel* woodLabel_ = nullptr;
    QLabel* stoneLabel_ = nullptr;
    QLabel* cultureLabel_ = nullptr;
    QLabel* metalLabel_ = nullptr;
    QLabel* faithLabel_ = nullptr;
    QLabel* ironLabel_ = nullptr;
    QLabel* horsesLabel_ = nullptr;
    QLabel* saltLabel_ = nullptr;
    QLabel* clothLabel_ = nullptr;
    QLabel* populationLabel_ = nullptr;
    QLabel* metalRowLabel_ = nullptr;
    QLabel* faithRowLabel_ = nullptr;
    QLabel* ironRowLabel_ = nullptr;
    QLabel* horsesRowLabel_ = nullptr;
    QLabel* saltRowLabel_ = nullptr;
    QLabel* clothRowLabel_ = nullptr;
    QLabel* weatherLabel_ = nullptr;
    QLabel* happinessLabel_ = nullptr;
    QLabel* ratesLabel_ = nullptr;
    QLabel* jobsLabel_ = nullptr;
    QLabel* soldiersLabel_ = nullptr;
    QTableWidget* eventTable_ = nullptr;
    QTableWidget* intelTable_ = nullptr;
    QLabel* upkeepLabel_ = nullptr;
    QLabel* victoryLabel_ = nullptr;
    QLabel* eventLabel_ = nullptr;

    QSpinBox* farmerSpin_ = nullptr;
    QSpinBox* craftsmanSpin_ = nullptr;
    QSpinBox* researcherSpin_ = nullptr;
    QSpinBox* adminSpin_ = nullptr;
    QPushButton* gatherFoodBtn_ = nullptr;
    QPushButton* gatherGoldBtn_ = nullptr;
    QPushButton* gatherScienceBtn_ = nullptr;
    QTimer* timer_ = nullptr;

    QComboBox* cityCombo_ = nullptr;
    QPushButton* createCityBtn_ = nullptr;
    QPushButton* renameCityBtn_ = nullptr;
    QLabel* cityCostLabel_ = nullptr;
    QComboBox* transferCityCombo_ = nullptr;
    QComboBox* transferCommodityCombo_ = nullptr;
    QSpinBox* transferAmountSpin_ = nullptr;
    QLabel* transferCostLabel_ = nullptr;
    QPushButton* transferBtn_ = nullptr;
    QPushButton* multiTransferBtn_ = nullptr;

    QGraphicsView* mapView_ = nullptr;
    QGraphicsScene* mapScene_ = nullptr;
    QLabel* roadLabel_ = nullptr;
    QPushButton* roadBtn_ = nullptr;
    QComboBox* roadCityCombo_ = nullptr;
    QComboBox* diploFactionCombo_ = nullptr;
    QLabel* diploStatusLabel_ = nullptr;
    QLabel* politicsL1_ = nullptr;
    QLabel* politicsL2_ = nullptr;
    QLabel* politicsL3_ = nullptr;
    QLabel* politicsL4_ = nullptr;
    QLabel* politicsL5_ = nullptr;
    QLabel* politicsL6_ = nullptr;
    QPushButton* diploBribeBtn_ = nullptr;
    QPushButton* diploDeclareBtn_ = nullptr;
    QPushButton* diploMarriageBtn_ = nullptr;
    QPushButton* diploNegotiateBtn_ = nullptr;
    QPushButton* diploTradeBtn_ = nullptr;
    QPushButton* diploAidBtn_ = nullptr;
    QPushButton* diploSpyBtn_ = nullptr;
    QPushButton* diploDemandBtn_ = nullptr;
    QComboBox* militaryPolicyCombo_ = nullptr;
    QSpinBox* recruitSpin_ = nullptr;
    QSpinBox* trainSwordSpin_ = nullptr;
    QSpinBox* trainCavSpin_ = nullptr;
    QSpinBox* trainArcherSpin_ = nullptr;
    QSpinBox* trainPikeSpin_ = nullptr;
    QPushButton* recruitBtn_ = nullptr;
    QPushButton* trainSwordBtn_ = nullptr;
    QPushButton* trainCavBtn_ = nullptr;
    QPushButton* trainArcherBtn_ = nullptr;
    QPushButton* trainPikeBtn_ = nullptr;
    QComboBox* battleFactionCombo_ = nullptr;
    QPushButton* raidBtn_ = nullptr;
    QPushButton* siegeBtn_ = nullptr;
    QSpinBox* simOurMilitiaSpin_ = nullptr;
    QSpinBox* simOurSwordSpin_ = nullptr;
    QSpinBox* marchMilitiaSpin_ = nullptr;
    QSpinBox* marchSwordSpin_ = nullptr;
    QSpinBox* marchCavSpin_ = nullptr;
    QSpinBox* marchArcherSpin_ = nullptr;
    QSpinBox* simOurCavSpin_ = nullptr;
    QSpinBox* simOurArcherSpin_ = nullptr;
    QSpinBox* simOurPikeSpin_ = nullptr;
    QSpinBox* simEnemyMilitiaSpin_ = nullptr;
    QSpinBox* simEnemySwordSpin_ = nullptr;
    QSpinBox* simEnemyCavSpin_ = nullptr;
    QSpinBox* simEnemyArcherSpin_ = nullptr;
    QSpinBox* marchPikeSpin_ = nullptr;
    QSpinBox* simEnemyPikeSpin_ = nullptr;
    QSpinBox* simDefenseSpin_ = nullptr;
    QDoubleSpinBox* simMoraleSpin_ = nullptr;
    QPushButton* simBtn_ = nullptr;
    QLabel* simResultLabel_ = nullptr;

    QLabel* tradeInfoLabel_ = nullptr;
    QComboBox* tradeCommodityCombo_ = nullptr;
    QSpinBox* tradeAmountSpin_ = nullptr;
    QPushButton* tradeSellBtn_ = nullptr;
    QPushButton* tradeBuyBtn_ = nullptr;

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
    QPushButton* foundryBtn_ = nullptr;
    QPushButton* shrineBtn_ = nullptr;
    QPushButton* saltworksBtn_ = nullptr;
    QPushButton* textileBtn_ = nullptr;
    QPushButton* wallBtn_ = nullptr;
    QPushButton* agricultureTechBtn_ = nullptr;
    QPushButton* industryTechBtn_ = nullptr;
    QPushButton* governanceTechBtn_ = nullptr;
    QPushButton* educationTechBtn_ = nullptr;
    QPushButton* commerceTechBtn_ = nullptr;
    QPushButton* urbanPlanningTechBtn_ = nullptr;
    QPushButton* civilServiceTechBtn_ = nullptr;
    QPushButton* cultureTechBtn_ = nullptr;
    QPushButton* sanitationTechBtn_ = nullptr;
    QPushButton* metallurgyTechBtn_ = nullptr;
    QPushButton* theologyTechBtn_ = nullptr;
    QPushButton* engineeringTechBtn_ = nullptr;
    QPushButton* navigationTechBtn_ = nullptr;
    QPushButton* philosophyTechBtn_ = nullptr;
    QPushButton* logisticsTechBtn_ = nullptr;
    QPushButton* militaryTechBtn_ = nullptr;
    QPushButton* cavalryTechBtn_ = nullptr;
    QPushButton* armorTechBtn_ = nullptr;
    QPushButton* siegeTechBtn_ = nullptr;
    QPushButton* archeryTechBtn_ = nullptr;
    QPushButton* pikeTechBtn_ = nullptr;
    QPushButton* saltTechBtn_ = nullptr;
    QPushButton* bankingTechBtn_ = nullptr;
    QPushButton* textileTechBtn_ = nullptr;

    QPushButton* politicsT1A_ = nullptr;
    QPushButton* politicsT1B_ = nullptr;
    QPushButton* politicsT2A_ = nullptr;
    QPushButton* politicsT2B_ = nullptr;
    QPushButton* politicsT3A_ = nullptr;
    QPushButton* politicsT3B_ = nullptr;
    QPushButton* politicsT4A_ = nullptr;
    QPushButton* politicsT4B_ = nullptr;
    QPushButton* politicsT5A_ = nullptr;
    QPushButton* politicsT5B_ = nullptr;
    QPushButton* politicsT6A_ = nullptr;
    QPushButton* politicsT6B_ = nullptr;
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

    // A* Pathfinding
    struct PathNode {
        int x, y;
        int gCost = 0; // cost from start
        int hCost = 0; // heuristic cost to end
        const PathNode* parent = nullptr;
        int fCost() const { return gCost + hCost; }
        bool operator>(const PathNode& other) const { return fCost() > other.fCost(); }
    };

    int getMovementCost(TerrainType terrain) const {
        switch (terrain) {
            case TerrainType::Plain: return 1;
            case TerrainType::Forest: return 2;
            case TerrainType::Mountain: return 5;
            case TerrainType::Water: return 999; // Impassable
        }
        return 1;
    }

    QVector<QPoint> findPath(QPoint start, QPoint end) const {
        QVector<QPoint> path;
        if (start == end || start.x() < 0 || start.y() < 0 || end.x() < 0 || end.y() < 0 ||
            start.x() >= MAP_WIDTH || start.y() >= MAP_HEIGHT || end.x() >= MAP_WIDTH || end.y() >= MAP_HEIGHT) {
            return path;
        }

        auto manhattan = [](QPoint a, QPoint b) { return std::abs(a.x() - b.x()) + std::abs(a.y() - b.y()); };

        std::vector<PathNode> allNodes;
        allNodes.reserve(MAP_WIDTH * MAP_HEIGHT);

        std::priority_queue<std::pair<int, PathNode*>, std::vector<std::pair<int, PathNode*>>, std::greater<std::pair<int, PathNode*>>> openList;
        std::unordered_set<int> closedSet; // Key: y * MAP_WIDTH + x

        allNodes.push_back({start.x(), start.y(), 0, manhattan(start, end), nullptr});
        openList.push({allNodes.back().fCost(), &allNodes.back()});

        int dx[] = {0, 0, 1, -1};
        int dy[] = {1, -1, 0, 0};

        const PathNode* destNode = nullptr;

        while (!openList.empty()) {
            PathNode* currentNode = openList.top().second;
            openList.pop();

            if (currentNode->x == end.x() && currentNode->y == end.y()) {
                destNode = currentNode;
                break;
            }

            int currentKey = currentNode->y * MAP_WIDTH + currentNode->x;
            if (closedSet.count(currentKey)) continue;
            closedSet.insert(currentKey);

            for (int i = 0; i < 4; ++i) {
                int nextX = currentNode->x + dx[i];
                int nextY = currentNode->y + dy[i];

                if (nextX < 0 || nextY < 0 || nextX >= MAP_WIDTH || nextY >= MAP_HEIGHT) continue;

                int nextKey = nextY * MAP_WIDTH + nextX;
                if (closedSet.count(nextKey)) continue;

                int moveCost = getMovementCost(mapGrid_[nextX][nextY].terrain);
                if (moveCost >= 999) continue;

                int newGCost = currentNode->gCost + moveCost;

                // This is a simplification. A real A* would check if the node is already in openList
                // and update it if this path is better. For this game, we can just add it.
                allNodes.push_back({nextX, nextY, newGCost, manhattan({nextX, nextY}, end), currentNode});
                openList.push({allNodes.back().fCost(), &allNodes.back()});
            }
        }

        if (destNode) {
            const PathNode* current = destNode;
            while (current) {
                path.prepend(QPoint(current->x, current->y));
                current = current->parent;
            }
        }

        return path;
    }

    void doTrainUnit(const QString& unitType, [[maybe_unused]] int amount) {
        // This is a placeholder to show how to convert other training actions
        if (unitType == "Sword") {
             // ... check costs for swordsmen ...
             // ... create event ...
        }
    }

    QString buildingTooltip(const QString& name, int level, double gold, double wood, double stone, double culture,
                            const QString& bonus, const QString& unlockInfo) const {
        QString costText = QString("金币 %1").arg(QString::number(gold, 'f', 2));
        if (wood > 0.0) costText += QString(", 木材 %1").arg(QString::number(wood, 'f', 2));
        if (stone > 0.0) costText += QString(", 石材 %1").arg(QString::number(stone, 'f', 2));
        if (culture > 0.0) costText += QString(", 文化 %1").arg(QString::number(culture, 'f', 2));
        return QString("%1\n当前等级: Lv.%2\n下次升级花费: %3\n升级增益: %4\n解锁条件: %5")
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
        return QString("%1\n状态: %2\n研究花费: %3\n效果: %4\n前置: %5\n科技通胀系数: x%6")
            .arg(name)
            .arg(done > 0 ? "已完成" : "未研究")
            .arg(costText)
            .arg(bonus)
            .arg(prereqInfo)
            .arg(QString::number(infl, 'f', 2));
    }

    int& politicsTierRef(int tier) {
        if (tier == 1) return state_.politicsTier1;
        if (tier == 2) return state_.politicsTier2;
        if (tier == 3) return state_.politicsTier3;
        if (tier == 4) return state_.politicsTier4;
        if (tier == 5) return state_.politicsTier5;
        if (tier == 6) return state_.politicsTier6;
        throw std::runtime_error("Invalid politics tier.");
    }

    QString politicsTooltip(const QString& name, int tier, int optionId, double baseCultureCost,
                            const QString& effect, const QString& prereqInfo) const {
        const double infl = politicsInflation(state_);
        const double cost = baseCultureCost * infl;
        const int tierChosen = (tier == 1) ? state_.politicsTier1 :
                               (tier == 2) ? state_.politicsTier2 :
                               (tier == 3) ? state_.politicsTier3 :
                               (tier == 4) ? state_.politicsTier4 :
                               (tier == 5) ? state_.politicsTier5 :
                               state_.politicsTier6;
        const QString status =
            (tierChosen == 0) ? "未推行" :
            (tierChosen == optionId) ? "已推行" :
            "同层已选择其他政治(互斥)";
        return QString("%1\n层级: %2\n状态: %3\n推行花费: 文化 %4\n效果: %5\n前置: %6\n政治通胀系数: x%7")
            .arg(name)
            .arg(tier)
            .arg(status)
            .arg(QString::number(cost, 'f', 2))
            .arg(effect)
            .arg(prereqInfo)
            .arg(QString::number(infl, 'f', 2));
    }

    bool tryAdoptPolitics(int tier, int optionId, double baseCultureCost,
                          const std::function<bool(const GameState&)>& prereqFn,
                          const QString& name) {
        int& ref = politicsTierRef(tier);
        if (ref != 0) {
            if (ref == optionId) showInfo(QString("政治已推行: %1").arg(name));
            else showInfo(QString("同层政治互斥：本层已推行其他政策"));
            return false;
        }
        if (!prereqFn(state_)) {
            showInfo(QString("政治前置条件未满足: %1").arg(name));
            return false;
        }

        const double cost = baseCultureCost * politicsInflation(state_);
        if (!spendCost(0.0, 0.0, 0.0, 0.0, 0.0, cost)) {
            showInfo(QString("文化点不足，无法推行政治: %1").arg(name));
            return false;
        }

        ref = optionId;
        // Once politics tree starts, legacy policy is ignored.
        state_.policy = 0;
        showInfo(QString("政治推行完成: %1").arg(name));
        return true;
    }

    void refreshPoliticsUI() {
        auto setBtn = [&](QPushButton* btn, const QString& baseText, int tier, int optionId, bool prereqOk,
                          double baseCulture, const QString& effect, const QString& prereqInfo) {
            const int tierChosen = (tier == 1) ? state_.politicsTier1 :
                                   (tier == 2) ? state_.politicsTier2 :
                                   (tier == 3) ? state_.politicsTier3 :
                                   (tier == 4) ? state_.politicsTier4 :
                                   (tier == 5) ? state_.politicsTier5 :
                                   state_.politicsTier6;
            if (tierChosen == optionId) {
                btn->setText(QString("已推行: %1").arg(baseText));
                btn->setEnabled(false);
            } else if (tierChosen != 0) {
                btn->setText(QString("互斥: %1").arg(baseText));
                btn->setEnabled(false);
            } else {
                btn->setText(QString("推行: %1").arg(baseText));
                btn->setEnabled(prereqOk);
            }
            btn->setToolTip(politicsTooltip(baseText, tier, optionId, baseCulture, effect, prereqInfo));
        };

        const bool t1Prereq = (state_.governanceTech > 0);
        const bool t1Visible = t1Prereq || state_.politicsTier1 != 0;
        if (politicsL1_) politicsL1_->setVisible(t1Visible);
        politicsT1A_->setVisible(t1Visible);
        politicsT1B_->setVisible(t1Visible);
        setBtn(politicsT1A_, "自治", 1, 1, t1Prereq, 160.0,
               "文化 +15%，科技 +5%，金币 -5%", "需要科技: 石工学");
        setBtn(politicsT1B_, "集权", 1, 2, t1Prereq, 160.0,
               "金币 +8%，石材 +10%，金属 +8%，文化 -5%", "需要科技: 石工学");

        const bool t2Prereq = (state_.politicsTier1 != 0 && state_.commerceTech > 0);
        const bool t2Visible = t2Prereq || state_.politicsTier2 != 0;
        if (politicsL2_) politicsL2_->setVisible(t2Visible);
        politicsT2A_->setVisible(t2Visible);
        politicsT2B_->setVisible(t2Visible);
        QString t2AName = "开放贸易";
        QString t2ABonus = "金币 +12%，文化 +5%，木材 -5%，石材 -5%";
        QString t2BName = "自给自足";
        QString t2BBonus = "木材 +15%，石材 +12%，金属 +10%，金币 -5%";
        if (state_.politicsTier1 == 1) {
            t2AName = "议会制";
            t2ABonus = "文化 +12%，科技 +6%，金币 -4%";
            t2BName = "城邦联盟";
            t2BBonus = "粮食 +8%，文化 +8%，金币 -6%";
        } else if (state_.politicsTier1 == 2) {
            t2AName = "官僚扩张";
            t2ABonus = "金币 +10%，石材 +8%，文化 -6%";
            t2BName = "工程国家";
            t2BBonus = "木材 +8%，金属 +12%，金币 -6%";
        }
        setBtn(politicsT2A_, t2AName, 2, 1, t2Prereq, 260.0,
               t2ABonus, "需要: 第一层已推行 + 科技: 商贸学");
        setBtn(politicsT2B_, t2BName, 2, 2, t2Prereq, 260.0,
               t2BBonus, "需要: 第一层已推行 + 科技: 商贸学");

        const bool t3Prereq = (state_.politicsTier2 != 0);
        const bool t3Visible = t3Prereq || state_.politicsTier3 != 0;
        if (politicsL3_) politicsL3_->setVisible(t3Visible);
        politicsT3A_->setVisible(t3Visible);
        politicsT3B_->setVisible(t3Visible);
        QString t3AName = "学术优先";
        QString t3ABonus = "科技 +18%，文化 +6%，金币 -5%";
        QString t3BName = "法典化";
        QString t3BBonus = "文化 +15%，金币 +6%，科技 -6%";
        QString t3PrereqInfo = "需要: 第二层已推行";
        if (state_.politicsTier1 == 1 && state_.politicsTier2 == 1) {
            t3AName = "学术优先";
            t3ABonus = "科技 +18%，文化 +6%，金币 -5%";
            t3BName = "法典化";
            t3BBonus = "文化 +15%，金币 +6%，科技 -6%";
        } else if (state_.politicsTier1 == 1 && state_.politicsTier2 == 2) {
            t3AName = "协商自治";
            t3ABonus = "文化 +12%，粮食 +6%，金币 -6%";
            t3BName = "联邦化";
            t3BBonus = "文化 +10%，科技 +6%，金币 -6%";
        } else if (state_.politicsTier1 == 2 && state_.politicsTier2 == 1) {
            t3AName = "中央法度";
            t3ABonus = "金币 +10%，文化 -6%，科技 +4%";
            t3BName = "财税改革";
            t3BBonus = "金币 +12%，文化 -8%";
        } else if (state_.politicsTier1 == 2 && state_.politicsTier2 == 2) {
            t3AName = "工业动员";
            t3ABonus = "木材 +10%，金属 +10%，金币 -6%";
            t3BName = "技术官僚";
            t3BBonus = "科技 +10%，金币 +6%，文化 -6%";
        }
        setBtn(politicsT3A_, t3AName, 3, 1, t3Prereq, 420.0,
               t3ABonus, t3PrereqInfo);
        setBtn(politicsT3B_, t3BName, 3, 2, t3Prereq, 420.0,
               t3BBonus, t3PrereqInfo);

        const bool t4Prereq = (state_.politicsTier3 != 0);
        const bool t4Visible = t4Prereq || state_.politicsTier4 != 0;
        if (politicsL4_) politicsL4_->setVisible(t4Visible);
        politicsT4A_->setVisible(t4Visible);
        politicsT4B_->setVisible(t4Visible);
        QString t4AName = "改革方案A";
        QString t4ABonus = "全局产出 +8%，文化 -5%";
        QString t4BName = "改革方案B";
        QString t4BBonus = "文化 +18%，金币 -6%";
        QString t4PrereqInfo = "需要: 第三层已推行";
        if (state_.politicsTier1 == 1 && state_.politicsTier2 == 1 && state_.politicsTier3 == 1) {
            t4AName = "学研联盟";
            t4ABonus = "科技 +12%，文化 +8%，金币 -4%";
            t4BName = "规范扩展";
            t4BBonus = "文化 +12%，金币 +6%，科技 -4%";
        } else if (state_.politicsTier1 == 1 && state_.politicsTier2 == 1 && state_.politicsTier3 == 2) {
            t4AName = "法典完善";
            t4ABonus = "文化 +15%，金币 +6%，科技 -4%";
            t4BName = "协商改制";
            t4BBonus = "文化 +10%，科技 +8%，金币 -6%";
        } else if (state_.politicsTier1 == 1 && state_.politicsTier2 == 2 && state_.politicsTier3 == 1) {
            t4AName = "自治深化";
            t4ABonus = "文化 +12%，粮食 +8%，金币 -6%";
            t4BName = "联盟整合";
            t4BBonus = "文化 +10%，科技 +6%，金币 -6%";
        } else if (state_.politicsTier1 == 1 && state_.politicsTier2 == 2 && state_.politicsTier3 == 2) {
            t4AName = "联邦议程";
            t4ABonus = "科技 +10%，文化 +8%，金币 -6%";
            t4BName = "区域均衡";
            t4BBonus = "粮食 +10%，文化 +6%，金币 -6%";
        } else if (state_.politicsTier1 == 2 && state_.politicsTier2 == 1 && state_.politicsTier3 == 1) {
            t4AName = "统合法制";
            t4ABonus = "金币 +12%，文化 -8%，科技 +4%";
            t4BName = "财政集约";
            t4BBonus = "金币 +15%，文化 -10%";
        } else if (state_.politicsTier1 == 2 && state_.politicsTier2 == 1 && state_.politicsTier3 == 2) {
            t4AName = "税制改革";
            t4ABonus = "金币 +14%，文化 -10%";
            t4BName = "科政协同";
            t4BBonus = "科技 +10%，金币 +6%，文化 -6%";
        } else if (state_.politicsTier1 == 2 && state_.politicsTier2 == 2 && state_.politicsTier3 == 1) {
            t4AName = "产业扩张";
            t4ABonus = "木材 +12%，金属 +12%，金币 -6%";
            t4BName = "工程统筹";
            t4BBonus = "石材 +12%，金币 +6%，文化 -8%";
        } else if (state_.politicsTier1 == 2 && state_.politicsTier2 == 2 && state_.politicsTier3 == 2) {
            t4AName = "技官集权";
            t4ABonus = "科技 +12%，金币 +8%，文化 -6%";
            t4BName = "理性治理";
            t4BBonus = "科技 +10%，文化 +6%，信仰 -6%";
        }
        setBtn(politicsT4A_, t4AName, 4, 1, t4Prereq, 620.0,
               t4ABonus, t4PrereqInfo);
        setBtn(politicsT4B_, t4BName, 4, 2, t4Prereq, 620.0,
               t4BBonus, t4PrereqInfo);

        auto pathDigits = [&](int upto) {
            QString res;
            for (int i = 1; i <= upto; ++i) {
                int v = (i == 1) ? state_.politicsTier1 :
                        (i == 2) ? state_.politicsTier2 :
                        (i == 3) ? state_.politicsTier3 :
                        (i == 4) ? state_.politicsTier4 :
                        (i == 5) ? state_.politicsTier5 :
                        state_.politicsTier6;
                if (v == 0) return QString();
                res += QString::number(v);
            }
            return res;
        };

        const bool t5Prereq = (state_.politicsTier4 != 0);
        const bool t5Visible = t5Prereq || state_.politicsTier5 != 0;
        if (politicsL5_) politicsL5_->setVisible(t5Visible);
        politicsT5A_->setVisible(t5Visible);
        politicsT5B_->setVisible(t5Visible);
        const QString path4 = pathDigits(4);
        const QString t5Prefix = path4.isEmpty() ? "路线????" : QString("路线%1").arg(path4);
        QString t5AName = QString("%1·方案A").arg(t5Prefix);
        QString t5ABonus = "文化 +12%，科技 +6%，金币 -4%";
        QString t5BName = QString("%1·方案B").arg(t5Prefix);
        QString t5BBonus = "金币 +10%，金属 +8%，文化 -6%";
        if (state_.politicsTier4 == 2) {
            t5BBonus = "金币 +10%，金属 +8%，文化 -6%，信仰 +12%";
        }
        QString t5PrereqInfo = QString("需要: 第四层已推行 | 路径 %1").arg(path4.isEmpty() ? "未定" : path4);
        setBtn(politicsT5A_, t5AName, 5, 1, t5Prereq, 820.0,
               t5ABonus, t5PrereqInfo);
        setBtn(politicsT5B_, t5BName, 5, 2, t5Prereq, 820.0,
               t5BBonus, t5PrereqInfo);

        const bool t6Prereq = (state_.politicsTier5 != 0);
        const bool t6Visible = t6Prereq || state_.politicsTier6 != 0;
        if (politicsL6_) politicsL6_->setVisible(t6Visible);
        politicsT6A_->setVisible(t6Visible);
        politicsT6B_->setVisible(t6Visible);
        const QString path5 = pathDigits(5);
        const QString t6Prefix = path5.isEmpty() ? "路线?????" : QString("路线%1").arg(path5);
        QString t6AName = QString("%1·方案A").arg(t6Prefix);
        QString t6ABonus = "文化 +8%，布料 +15%";
        QString t6BName = QString("%1·方案B").arg(t6Prefix);
        QString t6BBonus = "金币 +6%，金属 +5%，布料 -8%";
        QString t6PrereqInfo = QString("需要: 第五层已推行 | 路径 %1").arg(path5.isEmpty() ? "未定" : path5);
        setBtn(politicsT6A_, t6AName, 6, 1, t6Prereq, 980.0,
               t6ABonus, t6PrereqInfo);
        setBtn(politicsT6B_, t6BName, 6, 2, t6Prereq, 980.0,
               t6BBonus, t6PrereqInfo);
    }

    TradeCommodity currentTradeCommodity() const {
        return static_cast<TradeCommodity>(tradeCommodityCombo_->currentData().toInt());
    }

    bool canForeignTradeNow(QString& reason) const {
        if (state_.commerceTech <= 0) {
            reason = "需要科技: 商贸学";
            return false;
        }
        if (state_.marketLevel <= 0) {
            reason = "需要建筑: 市场 Lv.1";
            return false;
        }
        if (!foreignTradeEnabledByPolitics(state_)) {
            reason = "已选择政治: 自给自足(同外国贸易被禁用)";
            return false;
        }
        reason.clear();
        return true;
    }

    double tradeBuyPriceGoldPerUnit(TradeCommodity c) const {
        const double base = tradeBasePriceGoldPerUnit(c);
        const bool openTrade = (state_.politicsTier2 == 1);
        const double spread = openTrade ? 1.10 : 1.22;
        return base * spread * foreignTradeInflation(state_);
    }

    double tradeSellPriceGoldPerUnit(TradeCommodity c) const {
        const double base = tradeBasePriceGoldPerUnit(c);
        const bool openTrade = (state_.politicsTier2 == 1);
        const double spread = openTrade ? 0.90 : 0.78;
        return base * spread / foreignTradeInflation(state_);
    }

    int cityIndexById(int id) const {
        for (size_t i = 0; i < cities_.size(); ++i) {
            if (cities_[i].id == id) return static_cast<int>(i);
        }
        return -1;
    }

    QPointF playerCityPixelPos(int cityId) const {
        const int idx = cityIndexById(cityId);
        if (idx < 0) return QPointF(0, 0);
        const int x = cities_[idx].gridX * MAP_TILE_SIZE + MAP_TILE_SIZE / 2;
        const int y = cities_[idx].gridY * MAP_TILE_SIZE + MAP_TILE_SIZE / 2;
        return QPointF(x, y);
    }

    QPointF aiCityPixelPos(int factionIdx, int cityIdx) const {
        if (factionIdx < 0 || factionIdx >= aiFactions_.size()) return QPointF(0, 0);
        const auto& f = aiFactions_[factionIdx];
        if (cityIdx < 0 || cityIdx >= f.cities.size()) return QPointF(0, 0);
        return QPointF(f.cities[cityIdx].x, f.cities[cityIdx].y);
    }

    int transferTravelSeconds(int srcId, int dstId, TransferResource r) const {
        const int srcIdx = cityIndexById(srcId);
        const int dstIdx = cityIndexById(dstId);
        if (srcIdx < 0 || dstIdx < 0) return 10;
        const int dx = std::abs(cities_[srcIdx].gridX - cities_[dstIdx].gridX);
        const int dy = std::abs(cities_[srcIdx].gridY - cities_[dstIdx].gridY);
        const int dist = dx + dy;
        double base = 18.0 + dist * 4.0;
        if (r == TransferResource::Militia || r == TransferResource::Swordsmen ||
            r == TransferResource::Cavalry || r == TransferResource::Archers ||
            r == TransferResource::Pikemen) {
            base *= 1.15; // 军队运送更慢
        }
        if (hasPlayerRoad(srcId, dstId)) base *= 0.8;
        if (state_.logisticsTech > 0) base *= 0.9;
        return std::max(8, static_cast<int>(std::round(base)));
    }

    int marchTravelSeconds(const QPointF& src, const QPointF& dst, bool siege) const {
        const double dx = dst.x() - src.x();
        const double dy = dst.y() - src.y();
        const double dist = std::sqrt(dx * dx + dy * dy);
        double base = 20.0 + dist / 18.0;
        if (siege) base *= 1.15;
        if (state_.logisticsTech > 0) base *= 0.9;
        return std::max(10, static_cast<int>(std::round(base)));
    }

    std::string roadKey(int a, int b) const {
        if (a > b) std::swap(a, b);
        return std::to_string(a) + "-" + std::to_string(b);
    }

    std::string nodeKeyPlayer(int id) const {
        return "P:" + std::to_string(id);
    }

    std::string nodeKeyAi(int factionIdx, int cityIdx) const {
        return "A:" + std::to_string(factionIdx) + ":" + std::to_string(cityIdx);
    }

    bool parseAiKey(const std::string& key, int& factionIdx, int& cityIdx) const {
        if (key.rfind("A:", 0) != 0) return false;
        const size_t p1 = key.find(':', 2);
        if (p1 == std::string::npos) return false;
        try {
            factionIdx = std::stoi(key.substr(2, p1 - 2));
            cityIdx = std::stoi(key.substr(p1 + 1));
            return true;
        } catch (...) {
            return false;
        }
    }

    std::string roadKeyNodes(const std::string& a, const std::string& b) const {
        if (a > b) return b + "|" + a;
        return a + "|" + b;
    }

    bool hasRoadNodes(const std::string& a, const std::string& b) const {
        if (a.empty() || b.empty() || a == b) return false;
        return roadLinks_.find(roadKeyNodes(a, b)) != roadLinks_.end();
    }

    bool hasPlayerRoad(int a, int b) const {
        if (a <= 0 || b <= 0 || a == b) return false;
        return hasRoadNodes(nodeKeyPlayer(a), nodeKeyPlayer(b));
    }

    void loadRoadLinks() {
        roadLinks_.clear();
        const std::string raw = db_.getMeta("road_links");
        if (raw.empty()) return;
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(raw), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isArray()) return;
        const QJsonArray arr = doc.array();
        for (const auto& entry : arr) {
            if (entry.isString()) {
                const QString key = entry.toString();
                if (!key.isEmpty()) roadLinks_.insert(key.toStdString());
                continue;
            }
            const QJsonObject obj = entry.toObject();
            const int a = obj.value("a").toInt();
            const int b = obj.value("b").toInt();
            if (a > 0 && b > 0 && a != b) {
                roadLinks_.insert(roadKeyNodes(nodeKeyPlayer(a), nodeKeyPlayer(b)));
            }
        }
    }

    void saveRoadLinks() {
        QJsonArray arr;
        for (const auto& key : roadLinks_) {
            arr.append(QString::fromStdString(key));
        }
        const QJsonDocument doc(arr);
        db_.setMeta("road_links", doc.toJson(QJsonDocument::Compact).toStdString());
    }

    bool hasAnyRoadFromCurrent() const {
        const std::string src = nodeKeyPlayer(currentCityId_);
        for (const auto& key : roadLinks_) {
            if (key.find(src + "|") == 0 || key.rfind("|" + src) == key.size() - src.size() - 1) {
                return true;
            }
        }
        return false;
    }

    void refreshRoadUI() {
        if (!roadLabel_) return;
        const QString targetKey = roadCityCombo_ ? roadCityCombo_->currentData().toString() : QString();
        if (targetKey.isEmpty()) {
            roadLabel_->setText(QString("道路连接: 无 | 已建道路 %1").arg(roadLinks_.size()));
            return;
        }
        const std::string src = nodeKeyPlayer(currentCityId_);
        const std::string dst = targetKey.toStdString();
        QString targetName = "未知";
        if (targetKey.startsWith("P:")) {
            const int id = targetKey.mid(2).toInt();
            targetName = QString::fromStdString(db_.cityName(id));
        } else if (targetKey.startsWith("A:")) {
            int fIdx = 0;
            int cIdx = 0;
            if (parseAiKey(dst, fIdx, cIdx) && fIdx >= 0 && fIdx < aiFactions_.size()) {
                const auto& f = aiFactions_[fIdx];
                if (cIdx >= 0 && cIdx < f.cities.size()) targetName = f.cities[cIdx].name;
            }
        }
        const bool linked = hasRoadNodes(src, dst);
        roadLabel_->setText(QString("道路连接: %1 | 目标: %2 | 已建道路 %3")
                                .arg(linked ? "已连接" : "未连接")
                                .arg(targetName)
                                .arg(roadLinks_.size()));
    }

    void refreshRoadTargets() {
        if (!roadCityCombo_) return;
        const QString currentKey = roadCityCombo_->currentData().toString();
        roadCityCombo_->blockSignals(true);
        roadCityCombo_->clear();
        for (const auto& city : cities_) {
            if (city.id == currentCityId_) continue;
            roadCityCombo_->addItem(QString::fromStdString(city.name) + " (我方)",
                                    QString::fromStdString(nodeKeyPlayer(city.id)));
        }
        for (int fIdx = 0; fIdx < aiFactions_.size(); ++fIdx) {
            const auto& f = aiFactions_[fIdx];
            if (f.relation <= 0) continue;
            for (int cIdx = 0; cIdx < f.cities.size(); ++cIdx) {
                const auto& c = f.cities[cIdx];
                if (!c.alive) continue;
                roadCityCombo_->addItem(c.name + " (" + f.name + ")",
                                        QString::fromStdString(nodeKeyAi(fIdx, cIdx)));
            }
        }
        const int restoreIdx = roadCityCombo_->findData(currentKey);
        if (restoreIdx >= 0) roadCityCombo_->setCurrentIndex(restoreIdx);
        else if (roadCityCombo_->count() > 0) roadCityCombo_->setCurrentIndex(0);
        roadCityCombo_->blockSignals(false);
        refreshRoadUI();
    }

    void loadWeather() {
        const std::string raw = db_.getMeta("weather_state");
        if (raw.empty()) {
            currentWeather_ = WeatherType::Clear;
            weatherRemainingSec_ = 180;
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(raw), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            currentWeather_ = WeatherType::Clear;
            weatherRemainingSec_ = 180;
            return;
        }
        const QJsonObject obj = doc.object();
        currentWeather_ = static_cast<WeatherType>(obj.value("type").toInt(0));
        weatherRemainingSec_ = obj.value("remain").toInt(180);
        if (weatherRemainingSec_ <= 0) weatherRemainingSec_ = 180;
    }

    void saveWeather() {
        QJsonObject obj;
        obj["type"] = static_cast<int>(currentWeather_);
        obj["remain"] = weatherRemainingSec_;
        const QJsonDocument doc(obj);
        db_.setMeta("weather_state", doc.toJson(QJsonDocument::Compact).toStdString());
    }

    void stepWeather(std::int64_t sec) {
        weatherRemainingSec_ -= static_cast<int>(sec);
        if (weatherRemainingSec_ > 0) return;
        // roll new weather
        const int roll = randInt(0, 99);
        if (roll < 40) currentWeather_ = WeatherType::Clear;
        else if (roll < 55) currentWeather_ = WeatherType::Sunny;
        else if (roll < 70) currentWeather_ = WeatherType::Rain;
        else if (roll < 85) currentWeather_ = WeatherType::Storm;
        else if (roll < 95) currentWeather_ = WeatherType::Drought;
        else currentWeather_ = WeatherType::Snow;
        weatherRemainingSec_ = randInt(150, 240);
        showInfo(QString("天气变化：%1").arg(weatherName(currentWeather_)));
        saveWeather();
    }

    double transportCostGoldPerUnit(TransferResource r) const {
        switch (r) {
        case TransferResource::Food: return 0.06;
        case TransferResource::Wood: return 0.10;
        case TransferResource::Stone: return 0.12;
        case TransferResource::Metal: return 0.20;
        case TransferResource::Science: return 1.50;  // fixed, independent fee
        case TransferResource::Culture: return 1.20;  // fixed, independent fee
        case TransferResource::Salt: return 0.16;
        case TransferResource::Cloth: return 0.18;
        case TransferResource::Population: return 0.30;
        case TransferResource::Militia: return 0.20;
        case TransferResource::Swordsmen: return 0.35;
        case TransferResource::Cavalry: return 0.45;
        case TransferResource::Archers: return 0.32;
        case TransferResource::Pikemen: return 0.38;
        }
        return 0.10;
    }

    double& commodityRef(GameState& s, TradeCommodity c) {
        switch (c) {
        case TradeCommodity::Food: return s.food;
        case TradeCommodity::Wood: return s.wood;
        case TradeCommodity::Stone: return s.stone;
        case TradeCommodity::Metal: return s.metal;
        case TradeCommodity::Salt: return s.salt;
        case TradeCommodity::Cloth: return s.cloth;
        case TradeCommodity::Population: return s.population;
        }
        throw std::runtime_error("Unknown commodity.");
    }

    double& transferResourceRef(GameState& s, TransferResource r) {
        switch (r) {
        case TransferResource::Food: return s.food;
        case TransferResource::Wood: return s.wood;
        case TransferResource::Stone: return s.stone;
        case TransferResource::Metal: return s.metal;
        case TransferResource::Science: return s.science;
        case TransferResource::Culture: return s.culture;
        case TransferResource::Salt: return s.salt;
        case TransferResource::Cloth: return s.cloth;
        case TransferResource::Population: return s.population;
        case TransferResource::Militia:
        case TransferResource::Swordsmen:
        case TransferResource::Cavalry:
        case TransferResource::Archers:
        case TransferResource::Pikemen:
            break;
        }
        throw std::runtime_error("Unknown transfer resource.");
    }

    bool isSoldierResource(TransferResource r) const {
        return r == TransferResource::Militia || r == TransferResource::Swordsmen || r == TransferResource::Cavalry ||
               r == TransferResource::Archers || r == TransferResource::Pikemen;
    }

    bool unlockedMetalResource(const GameState& s) const {
        return s.metallurgyTech > 0 || s.foundryLevel > 0;
    }

    bool unlockedFaithResource(const GameState& s) const {
        return s.theologyTech > 0 || s.shrineLevel > 0;
    }

    bool unlockedIronResource(const GameState& s) const {
        return s.metallurgyTech > 0 || s.foundryLevel > 0 || s.armorTech > 0;
    }

    bool unlockedHorsesResource(const GameState& s) const {
        return s.cavalryTech > 0 || s.farmLevel > 0;
    }

    bool unlockedSaltResource(const GameState& s) const {
        return s.saltTech > 0 || s.saltworksLevel > 0;
    }

    bool unlockedClothResource(const GameState& s) const {
        return s.textileTech > 0 || s.textileLevel > 0;
    }

    void refreshResourceCombos() {
        if (!transferCommodityCombo_ || !tradeCommodityCombo_) return;

        const int prevTransfer = transferCommodityCombo_->currentData().toInt();
        const int prevTrade = tradeCommodityCombo_->currentData().toInt();

        transferCommodityCombo_->blockSignals(true);
        transferCommodityCombo_->clear();
        transferCommodityCombo_->addItem("粮食", static_cast<int>(TransferResource::Food));
        transferCommodityCombo_->addItem("木材", static_cast<int>(TransferResource::Wood));
        transferCommodityCombo_->addItem("石材", static_cast<int>(TransferResource::Stone));
        if (unlockedMetalResource(state_)) transferCommodityCombo_->addItem("金属", static_cast<int>(TransferResource::Metal));
        transferCommodityCombo_->addItem("科技点", static_cast<int>(TransferResource::Science));
        transferCommodityCombo_->addItem("文化", static_cast<int>(TransferResource::Culture));
        if (unlockedSaltResource(state_)) transferCommodityCombo_->addItem("盐", static_cast<int>(TransferResource::Salt));
        if (unlockedClothResource(state_)) transferCommodityCombo_->addItem("布", static_cast<int>(TransferResource::Cloth));
        transferCommodityCombo_->addItem("人口", static_cast<int>(TransferResource::Population));
        transferCommodityCombo_->addItem("民兵", static_cast<int>(TransferResource::Militia));
        transferCommodityCombo_->addItem("剑兵", static_cast<int>(TransferResource::Swordsmen));
        transferCommodityCombo_->addItem("骑兵", static_cast<int>(TransferResource::Cavalry));
        transferCommodityCombo_->addItem("弓兵", static_cast<int>(TransferResource::Archers));
        transferCommodityCombo_->addItem("枪兵", static_cast<int>(TransferResource::Pikemen));
        const int transferIdx = transferCommodityCombo_->findData(prevTransfer);
        if (transferIdx >= 0) transferCommodityCombo_->setCurrentIndex(transferIdx);
        transferCommodityCombo_->blockSignals(false);

        tradeCommodityCombo_->blockSignals(true);
        tradeCommodityCombo_->clear();
        tradeCommodityCombo_->addItem("粮食", static_cast<int>(TradeCommodity::Food));
        tradeCommodityCombo_->addItem("木材", static_cast<int>(TradeCommodity::Wood));
        tradeCommodityCombo_->addItem("石材", static_cast<int>(TradeCommodity::Stone));
        if (unlockedMetalResource(state_)) tradeCommodityCombo_->addItem("金属", static_cast<int>(TradeCommodity::Metal));
        if (unlockedSaltResource(state_)) tradeCommodityCombo_->addItem("盐", static_cast<int>(TradeCommodity::Salt));
        if (unlockedClothResource(state_)) tradeCommodityCombo_->addItem("布", static_cast<int>(TradeCommodity::Cloth));
        tradeCommodityCombo_->addItem("人口", static_cast<int>(TradeCommodity::Population));
        const int tradeIdx = tradeCommodityCombo_->findData(prevTrade);
        if (tradeIdx >= 0) tradeCommodityCombo_->setCurrentIndex(tradeIdx);
        tradeCommodityCombo_->blockSignals(false);
    }

    int getSoldierCount(const GameState& s, TransferResource r) const {
        if (r == TransferResource::Militia) return s.militia;
        if (r == TransferResource::Swordsmen) return s.swordsmen;
        if (r == TransferResource::Cavalry) return s.cavalry;
        if (r == TransferResource::Archers) return s.archers;
        if (r == TransferResource::Pikemen) return s.pikemen;
        return 0;
    }

    void addSoldierCount(GameState& s, TransferResource r, int delta) {
        if (r == TransferResource::Militia) s.militia += delta;
        if (r == TransferResource::Swordsmen) s.swordsmen += delta;
        if (r == TransferResource::Cavalry) s.cavalry += delta;
        if (r == TransferResource::Archers) s.archers += delta;
        if (r == TransferResource::Pikemen) s.pikemen += delta;
    }

    void doTradeSell() {
        QString reason;
        if (!canForeignTradeNow(reason)) {
            showInfo(QString("无法对外贸易: %1").arg(reason));
            return;
        }

        const TradeCommodity c = currentTradeCommodity();
        const int amount = tradeAmountSpin_->value();
        double& stock = commodityRef(state_, c);
        if (stock < static_cast<double>(amount)) {
            showInfo("库存不足，无法卖出");
            return;
        }
        const double price = tradeSellPriceGoldPerUnit(c);
        stock -= static_cast<double>(amount);
        state_.gold += price * static_cast<double>(amount);
        state_.foreignTradeCount += 1;
        clampState(state_);
        showInfo(QString("对外卖出 %1 x%2，获得金币 %3")
                     .arg(tradeCommodityName(c))
                     .arg(amount)
                     .arg(QString::number(price * amount, 'f', 2)));
    }

    void doTradeBuy() {
        QString reason;
        if (!canForeignTradeNow(reason)) {
            showInfo(QString("无法对外贸易: %1").arg(reason));
            return;
        }

        const TradeCommodity c = currentTradeCommodity();
        const int amount = tradeAmountSpin_->value();
        const double price = tradeBuyPriceGoldPerUnit(c);
        const double total = price * static_cast<double>(amount);
        if (state_.gold < total) {
            showInfo("金币不足，无法购买");
            return;
        }
        state_.gold -= total;
        commodityRef(state_, c) += static_cast<double>(amount);
        state_.foreignTradeCount += 1;
        clampState(state_);
        showInfo(QString("对外购买 %1 x%2，花费金币 %3")
                     .arg(tradeCommodityName(c))
                     .arg(amount)
                     .arg(QString::number(total, 'f', 2)));
    }

    void refreshTradeUI() {
        QString reason;
        const bool ok = canForeignTradeNow(reason);
        tradeCommodityCombo_->setEnabled(ok);
        tradeAmountSpin_->setEnabled(ok);
        tradeSellBtn_->setEnabled(ok);
        tradeBuyBtn_->setEnabled(ok);

        const TradeCommodity c = currentTradeCommodity();
        const double infl = foreignTradeInflation(state_);
        const double buyP = tradeBuyPriceGoldPerUnit(c);
        const double sellP = tradeSellPriceGoldPerUnit(c);
        const QString modeNote = (state_.politicsTier2 == 1) ? "政治加成: 开放贸易" :
                                 (state_.politicsTier2 == 2) ? "政治限制: 自给自足" :
                                 "未选择第二层政治: 贸易条件较差";

        tradeInfoLabel_->setText(QString("状态: %1\n当前商品(%2): 买入 %3 金/单位 | 卖出 %4 金/单位\n贸易通胀系数: x%5 | 历史交易次数: %6")
                                     .arg(ok ? "可贸易" : QString("不可贸易(%1)").arg(reason))
                                     .arg(tradeCommodityName(c))
                                     .arg(QString::number(buyP, 'f', 3))
                                     .arg(QString::number(sellP, 'f', 3))
                                     .arg(QString::number(infl, 'f', 3))
                                     .arg(state_.foreignTradeCount));
        tradeInfoLabel_->setToolTip(modeNote);
        tradeSellBtn_->setToolTip(QString("卖出 1 单位可得 %1 金币(已含通胀/政治影响)").arg(QString::number(sellP, 'f', 3)));
        tradeBuyBtn_->setToolTip(QString("购买 1 单位需 %1 金币(已含通胀/政治影响)").arg(QString::number(buyP, 'f', 3)));
    }

    void refreshTransferUI() {
        const int targetId = transferCityCombo_->currentData().toInt();
        const bool validTarget = (targetId > 0 && targetId != currentCityId_);
        transferCommodityCombo_->setEnabled(validTarget);
        transferAmountSpin_->setEnabled(validTarget);
        transferBtn_->setEnabled(validTarget);
        if (multiTransferBtn_) multiTransferBtn_->setEnabled(validTarget);

        const TransferResource r = static_cast<TransferResource>(transferCommodityCombo_->currentData().toInt());
        const int amount = transferAmountSpin_->value();
        const int srcIndex = cityIndexById(currentCityId_);
        const int dstIndex = cityIndexById(targetId);
        const int distance = (srcIndex >= 0 && dstIndex >= 0) ? std::abs(dstIndex - srcIndex) : 0;
        const int cityCount = static_cast<int>(cities_.size());
        double unitCost = transportCostGoldPerUnit(r);
        double distanceFactor = 1.0;
        double cityCountFactor = 1.0;
        double techFactor = 1.0;
        double roadFactor = 1.0;
        if (r != TransferResource::Science && r != TransferResource::Culture) {
            distanceFactor = 1.0 + 0.15 * distance;
            cityCountFactor = 1.0 + 0.03 * std::max(0, cityCount - 1);
            if (state_.commerceTech > 0) techFactor *= 0.92;
            if (state_.urbanPlanningTech > 0) techFactor *= 0.90;
            if (state_.civilServiceTech > 0) techFactor *= 0.92;
            roadFactor = hasPlayerRoad(currentCityId_, targetId) ? 0.85 : 1.0;
            unitCost *= distanceFactor * cityCountFactor * techFactor * roadFactor;
        }
        const double total = unitCost * static_cast<double>(amount);
        const QString targetName = (targetId > 0) ? QString::fromStdString(db_.cityName(targetId)) : "无";
        const QString status = validTarget ? "可运输" : "请选择其他城市";
        transferCostLabel_->setText(QString("状态: %1\n目标: %2 | 运费: %3 金币 (每单位 %4)\n距离系数 x%5 | 城市数系数 x%6 | 科技系数 x%7 | 道路系数 x%8")
                                        .arg(status)
                                        .arg(targetName)
                                        .arg(QString::number(total, 'f', 2))
                                        .arg(QString::number(unitCost, 'f', 3))
                                        .arg(QString::number(distanceFactor, 'f', 2))
                                        .arg(QString::number(cityCountFactor, 'f', 2))
                                        .arg(QString::number(techFactor, 'f', 2))
                                        .arg(QString::number(roadFactor, 'f', 2)));
    }

    void doTransfer() {
        const int targetId = transferCityCombo_->currentData().toInt();
        if (targetId <= 0 || targetId == currentCityId_) {
            showInfo("请选择不同城市进行运输");
            return;
        }
        const TransferResource r = static_cast<TransferResource>(transferCommodityCombo_->currentData().toInt());
        const int amount = transferAmountSpin_->value();
        const int srcIndex = cityIndexById(currentCityId_);
        const int dstIndex = cityIndexById(targetId);
        const int distance = (srcIndex >= 0 && dstIndex >= 0) ? std::abs(dstIndex - srcIndex) : 0;
        const int cityCount = static_cast<int>(cities_.size());
        double unitCost = transportCostGoldPerUnit(r);
        double distanceFactor = 1.0;
        double cityCountFactor = 1.0;
        double techFactor = 1.0;
        double roadFactor = 1.0;
        if (r != TransferResource::Science && r != TransferResource::Culture) {
            distanceFactor = 1.0 + 0.15 * distance;
            cityCountFactor = 1.0 + 0.03 * std::max(0, cityCount - 1);
            if (state_.commerceTech > 0) techFactor *= 0.92;
            if (state_.urbanPlanningTech > 0) techFactor *= 0.90;
            if (state_.civilServiceTech > 0) techFactor *= 0.92;
            roadFactor = hasPlayerRoad(currentCityId_, targetId) ? 0.85 : 1.0;
            unitCost *= distanceFactor * cityCountFactor * techFactor * roadFactor;
        }
        const double totalCost = unitCost * static_cast<double>(amount);

        if (isSoldierResource(r)) {
            const int have = getSoldierCount(state_, r);
            if (have < amount) {
                showInfo("当前城市兵力不足");
                return;
            }
        } else if (r == TransferResource::Population) {
            if (state_.population < static_cast<double>(amount)) {
                showInfo("当前城市人口不足");
                return;
            }
        } else {
            double& srcStock = transferResourceRef(state_, r);
            if (srcStock < static_cast<double>(amount)) {
                showInfo("当前城市库存不足");
                return;
            }
        }
        if (state_.gold < totalCost) {
            showInfo("金币不足，无法支付运费");
            return;
        }

        if (r == TransferResource::Population) {
            GameState targetState;
            if (!db_.loadCity(targetId, targetState)) {
                showInfo("目标城市数据读取失败");
                return;
            }
            const double freeHousing = static_cast<double>(housingCapacity(targetState)) - targetState.population;
            if (freeHousing < static_cast<double>(amount)) {
                showInfo("目标城市人口上限不足，无法运输人口");
                return;
            }
        }

        bool atWarAny = false;
        for (const auto& f : aiFactions_) {
            if (f.atWar) { atWarAny = true; break; }
        }

        int effectiveAmount = amount;
        if (atWarAny) {
            const double chance = isSoldierResource(r) ? 0.08 : 0.22;
            if (rand01() < chance) {
                const double lossRate = 0.3 + rand01() * 0.3;
                const int lost = static_cast<int>(std::ceil(effectiveAmount * lossRate));
                effectiveAmount = std::max(0, effectiveAmount - lost);
                showInfo(QString("运输途中可能遭袭，预计损失 %1 单位").arg(lost));
            }
        }

        if (isSoldierResource(r)) {
            addSoldierCount(state_, r, -amount);
        } else if (r == TransferResource::Population) {
            state_.population -= static_cast<double>(amount);
        } else {
            double& srcStock = transferResourceRef(state_, r);
            srcStock -= static_cast<double>(amount);
        }
        state_.gold -= totalCost;
        clampState(state_);
        state_.lastSavedAt = nowEpochSec();
        db_.saveCity(currentCityId_, state_);

        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const int duration = transferTravelSeconds(currentCityId_, targetId, r);
        const QPointF srcPos = playerCityPixelPos(currentCityId_);
        const QPointF dstPos = playerCityPixelPos(targetId);
        GameEvent ev;
        ev.type = GameEventType::Transfer;
        ev.cityId = currentCityId_;
        ev.completionTime = now + duration;
        QJsonObject payload;
        payload["targetId"] = targetId;
        payload["resource"] = static_cast<int>(r);
        payload["amount"] = amount;
        payload["effectiveAmount"] = effectiveAmount;
        payload["goldCost"] = totalCost;
        payload["startTime"] = static_cast<double>(now);
        payload["duration"] = duration;
        payload["srcX"] = srcPos.x();
        payload["srcY"] = srcPos.y();
        payload["dstX"] = dstPos.x();
        payload["dstY"] = dstPos.y();
        payload["detail"] = QString("%1 x%2 -> %3")
                                .arg(transferResourceName(r))
                                .arg(effectiveAmount)
                                .arg(QString::fromStdString(db_.cityName(targetId)));
        ev.payload = payload;
        eventQueue_.push_back(ev);
        saveEventQueue();

        showInfo(QString("运输队已出发：%1 x%2 -> %3，预计 %4 秒抵达")
                     .arg(transferResourceName(r))
                     .arg(effectiveAmount)
                     .arg(QString::fromStdString(db_.cityName(targetId)))
                     .arg(duration));
    }

    std::vector<TransferResource> availableTransferResources() const {
        std::vector<TransferResource> res;
        res.push_back(TransferResource::Food);
        res.push_back(TransferResource::Wood);
        res.push_back(TransferResource::Stone);
        if (unlockedMetalResource(state_)) res.push_back(TransferResource::Metal);
        res.push_back(TransferResource::Science);
        res.push_back(TransferResource::Culture);
        if (unlockedSaltResource(state_)) res.push_back(TransferResource::Salt);
        if (unlockedClothResource(state_)) res.push_back(TransferResource::Cloth);
        res.push_back(TransferResource::Population);
        res.push_back(TransferResource::Militia);
        res.push_back(TransferResource::Swordsmen);
        res.push_back(TransferResource::Cavalry);
        res.push_back(TransferResource::Archers);
        res.push_back(TransferResource::Pikemen);
        return res;
    }

    void doMultiTransfer() {
        const int targetId = transferCityCombo_->currentData().toInt();
        if (targetId <= 0 || targetId == currentCityId_) {
            showInfo("请选择不同城市进行运输");
            return;
        }
        const auto resources = availableTransferResources();
        MultiTransferDialog dlg(this, resources);
        if (dlg.exec() != QDialog::Accepted) return;
        const auto items = dlg.items();
        if (items.empty()) {
            showInfo("未选择任何运输物资");
            return;
        }

        const int srcIndex = cityIndexById(currentCityId_);
        const int dstIndex = cityIndexById(targetId);
        const int distance = (srcIndex >= 0 && dstIndex >= 0) ? std::abs(dstIndex - srcIndex) : 0;
        const int cityCount = static_cast<int>(cities_.size());
        auto calcUnitCost = [&](TransferResource r) {
            double unitCost = transportCostGoldPerUnit(r);
            if (r != TransferResource::Science && r != TransferResource::Culture) {
                const double distanceFactor = 1.0 + 0.15 * distance;
                const double cityCountFactor = 1.0 + 0.03 * std::max(0, cityCount - 1);
                double techFactor = 1.0;
                if (state_.commerceTech > 0) techFactor *= 0.92;
                if (state_.urbanPlanningTech > 0) techFactor *= 0.90;
                if (state_.civilServiceTech > 0) techFactor *= 0.92;
                const double roadFactor = hasPlayerRoad(currentCityId_, targetId) ? 0.85 : 1.0;
                unitCost *= distanceFactor * cityCountFactor * techFactor * roadFactor;
            }
            return unitCost;
        };

        double totalCost = 0.0;
        int totalPopulation = 0;
        for (const auto& it : items) {
            const TransferResource r = it.first;
            const int amount = it.second;
            if (amount <= 0) continue;
            if (isSoldierResource(r)) {
                const int have = getSoldierCount(state_, r);
                if (have < amount) {
                    showInfo(QString("当前城市%1数量不足").arg(transferResourceName(r)));
                    return;
                }
            } else if (r == TransferResource::Population) {
                if (state_.population < static_cast<double>(amount)) {
                    showInfo("当前城市人口不足");
                    return;
                }
                totalPopulation += amount;
            } else {
                double& srcStock = transferResourceRef(state_, r);
                if (srcStock < static_cast<double>(amount)) {
                    showInfo(QString("当前城市%1库存不足").arg(transferResourceName(r)));
                    return;
                }
            }
            totalCost += calcUnitCost(r) * static_cast<double>(amount);
        }
        if (state_.gold < totalCost) {
            showInfo("金币不足，无法支付运费");
            return;
        }
        if (totalPopulation > 0) {
            GameState targetState;
            if (!db_.loadCity(targetId, targetState)) {
                showInfo("目标城市数据读取失败");
                return;
            }
            const double freeHousing = static_cast<double>(housingCapacity(targetState)) - targetState.population;
            if (freeHousing < static_cast<double>(totalPopulation)) {
                showInfo("目标城市人口上限不足，无法运输人口");
                return;
            }
        }

        bool atWarAny = false;
        for (const auto& f : aiFactions_) {
            if (f.atWar) { atWarAny = true; break; }
        }

        QJsonArray itemsJson;
        QStringList lossNotes;
        int maxDuration = 0;
        for (const auto& it : items) {
            const TransferResource r = it.first;
            const int amount = it.second;
            int effectiveAmount = amount;
            if (atWarAny) {
                const double chance = isSoldierResource(r) ? 0.08 : 0.22;
                if (rand01() < chance) {
                    const double lossRate = 0.3 + rand01() * 0.3;
                    const int lost = static_cast<int>(std::ceil(effectiveAmount * lossRate));
                    effectiveAmount = std::max(0, effectiveAmount - lost);
                    lossNotes << QString("%1 损失 %2").arg(transferResourceName(r)).arg(lost);
                }
            }
            if (isSoldierResource(r)) {
                addSoldierCount(state_, r, -amount);
            } else if (r == TransferResource::Population) {
                state_.population -= static_cast<double>(amount);
            } else {
                double& srcStock = transferResourceRef(state_, r);
                srcStock -= static_cast<double>(amount);
            }

            QJsonObject itemObj;
            itemObj["resource"] = static_cast<int>(r);
            itemObj["amount"] = amount;
            itemObj["effectiveAmount"] = effectiveAmount;
            itemsJson.append(itemObj);

            maxDuration = std::max(maxDuration, transferTravelSeconds(currentCityId_, targetId, r));
        }

        state_.gold -= totalCost;
        clampState(state_);
        state_.lastSavedAt = nowEpochSec();
        db_.saveCity(currentCityId_, state_);

        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const QPointF srcPos = playerCityPixelPos(currentCityId_);
        const QPointF dstPos = playerCityPixelPos(targetId);
        GameEvent ev;
        ev.type = GameEventType::Transfer;
        ev.cityId = currentCityId_;
        ev.completionTime = now + maxDuration;
        QJsonObject payload;
        payload["targetId"] = targetId;
        payload["items"] = itemsJson;
        payload["goldCost"] = totalCost;
        payload["startTime"] = static_cast<double>(now);
        payload["duration"] = maxDuration;
        payload["srcX"] = srcPos.x();
        payload["srcY"] = srcPos.y();
        payload["dstX"] = dstPos.x();
        payload["dstY"] = dstPos.y();

        QStringList parts;
        for (const auto& it : items) {
            parts << QString("%1 x%2").arg(transferResourceName(it.first)).arg(it.second);
        }
        payload["detail"] = QString("组合运输: %1 -> %2")
                                .arg(parts.join(", "))
                                .arg(QString::fromStdString(db_.cityName(targetId)));
        ev.payload = payload;
        eventQueue_.push_back(ev);
        saveEventQueue();

        if (!lossNotes.isEmpty()) {
            showInfo(QString("组合运输已出发，途中风险: %1").arg(lossNotes.join("；")));
        } else {
            showInfo(QString("组合运输已出发：%1 -> %2，预计 %3 秒抵达")
                         .arg(parts.join(", "))
                         .arg(QString::fromStdString(db_.cityName(targetId)))
                         .arg(maxDuration));
        }
    }

    double rand01() const {
        std::uniform_real_distribution<double> dist(0.0, 1.0);
        return dist(rng_);
    }

    int randInt(int minVal, int maxVal) const {
        std::uniform_int_distribution<int> dist(minVal, maxVal);
        return dist(rng_);
    }

    void initAiState() {
        aiFactions_.clear();
        const QVector<QString> names = {"北境联盟", "西域邦联", "南海王国"};
        for (int i = 0; i < names.size(); ++i) {
            AiFaction f;
            f.name = names[i];
            f.relation = 0;
            f.atWar = false;
            f.militia = 80 + i * 15;
            f.swordsmen = 25 + i * 10;
            f.cavalry = 12 + i * 6;
            f.archers = 18 + i * 8;
            f.pikemen = 15 + i * 7;
            f.gold = 2500 + i * 800;
            f.food = 2600 + i * 900;
            f.wood = 1600 + i * 600;
            f.stone = 1200 + i * 500;
            f.metal = 800 + i * 400;
            f.iron = 600 + i * 260;
            f.horses = 480 + i * 220;
            f.population = 1200 + i * 500;
            const int cityCount = 3;
            for (int c = 0; c < cityCount; ++c) {
                AiCity city;
                city.name = QString("%1-%2城").arg(names[i]).arg(c + 1);
                city.x = randInt(200, 1800);
                city.y = randInt(100, 1000);
                city.defense = randInt(120, 200);
                city.alive = true;
                city.gold = 300 + randInt(0, 200);
                city.food = 320 + randInt(0, 220);
                city.wood = 220 + randInt(0, 180);
                city.stone = 180 + randInt(0, 160);
                city.metal = 120 + randInt(0, 120);
                city.iron = 80 + randInt(0, 100);
                city.horses = 60 + randInt(0, 80);
                city.culture = 50 + randInt(0, 70);
                f.cities.push_back(city);
            }
            aiFactions_.push_back(f);
        }
    }

    void saveAiState() {
        QJsonArray factions;
        for (const auto& f : aiFactions_) {
            QJsonObject obj;
            obj["name"] = f.name;
            obj["relation"] = f.relation;
            obj["atWar"] = f.atWar;
            obj["militia"] = f.militia;
            obj["swordsmen"] = f.swordsmen;
            obj["cavalry"] = f.cavalry;
            obj["archers"] = f.archers;
            obj["pikemen"] = f.pikemen;
            obj["gold"] = f.gold;
            obj["food"] = f.food;
            obj["wood"] = f.wood;
            obj["stone"] = f.stone;
            obj["metal"] = f.metal;
            obj["iron"] = f.iron;
            obj["horses"] = f.horses;
            obj["population"] = f.population;
            QJsonArray cities;
            for (const auto& c : f.cities) {
                QJsonObject cobj;
                cobj["name"] = c.name;
                cobj["x"] = c.x;
                cobj["y"] = c.y;
                cobj["defense"] = c.defense;
                cobj["alive"] = c.alive;
                cobj["gold"] = c.gold;
                cobj["food"] = c.food;
                cobj["wood"] = c.wood;
                cobj["stone"] = c.stone;
                cobj["metal"] = c.metal;
                cobj["iron"] = c.iron;
                cobj["horses"] = c.horses;
                cobj["culture"] = c.culture;
                cities.append(cobj);
            }
            obj["cities"] = cities;
            obj["lastSpyTime"] = static_cast<double>(f.lastSpyTime);
            obj["lastSpyInfo"] = f.lastSpyInfo;
            factions.append(obj);
        }
        QJsonObject root;
        root["factions"] = factions;
        const QJsonDocument doc(root);
        db_.setMeta("ai_state", doc.toJson(QJsonDocument::Compact).toStdString());
    }

    void loadAiState() {
        const std::string raw = db_.getMeta("ai_state");
        if (raw.empty()) {
            initAiState();
            saveAiState();
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(raw), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            initAiState();
            saveAiState();
            return;
        }
        const QJsonObject root = doc.object();
        const QJsonArray factions = root.value("factions").toArray();
        aiFactions_.clear();
        for (const auto& entry : factions) {
            const QJsonObject obj = entry.toObject();
            AiFaction f;
            f.name = obj.value("name").toString();
            f.relation = obj.value("relation").toInt();
            f.atWar = obj.value("atWar").toBool();
            f.militia = obj.value("militia").toInt();
            f.swordsmen = obj.value("swordsmen").toInt();
            f.cavalry = obj.value("cavalry").toInt();
            f.archers = obj.value("archers").toInt();
            f.pikemen = obj.value("pikemen").toInt();
            f.gold = obj.value("gold").toDouble();
            f.food = obj.value("food").toDouble();
            f.wood = obj.value("wood").toDouble();
            f.stone = obj.value("stone").toDouble();
            f.metal = obj.value("metal").toDouble();
            f.iron = obj.value("iron").toDouble(300.0);
            f.horses = obj.value("horses").toDouble(220.0);
            f.population = obj.value("population").toDouble(1000.0);
            f.lastSpyTime = static_cast<qint64>(obj.value("lastSpyTime").toDouble());
            f.lastSpyInfo = obj.value("lastSpyInfo").toString("尚无情报");
            const QJsonArray cities = obj.value("cities").toArray();
            for (const auto& centry : cities) {
                const QJsonObject cobj = centry.toObject();
                AiCity c;
                c.name = cobj.value("name").toString();
                c.x = cobj.value("x").toInt();
                c.y = cobj.value("y").toInt();
                c.defense = cobj.value("defense").toInt(120);
                c.alive = cobj.value("alive").toBool(true);
                c.gold = cobj.value("gold").toDouble(240.0);
                c.food = cobj.value("food").toDouble(260.0);
                c.wood = cobj.value("wood").toDouble(180.0);
                c.stone = cobj.value("stone").toDouble(140.0);
                c.metal = cobj.value("metal").toDouble(100.0);
                c.iron = cobj.value("iron").toDouble(70.0);
                c.horses = cobj.value("horses").toDouble(50.0);
                c.culture = cobj.value("culture").toDouble(40.0);
                f.cities.push_back(c);
            }
            aiFactions_.push_back(f);
        }
        if (aiFactions_.isEmpty()) {
            initAiState();
            saveAiState();
        }
    }

    void renderMap() {
        mapScene_->clear();
        const int TILE_SIZE = MAP_TILE_SIZE;

        for (int x = 0; x < MAP_WIDTH; ++x) {
            for (int y = 0; y < MAP_HEIGHT; ++y) {
                QColor color;
                switch (mapGrid_[x][y].terrain) {
                    case TerrainType::Plain: color = QColor(144, 238, 144); break;
                    case TerrainType::Forest: color = QColor(34, 139, 34); break;
                    case TerrainType::Mountain: color = QColor(139, 69, 19); break;
                    case TerrainType::Water: color = QColor(100, 149, 237); break;
                }
                mapScene_->addRect(x * TILE_SIZE, y * TILE_SIZE, TILE_SIZE, TILE_SIZE, QPen(Qt::NoPen), QBrush(color));
            }
        }

        // Player cities
        for (const auto& city : cities_) {
            const int x = city.gridX * TILE_SIZE;
            const int y = city.gridY * TILE_SIZE;
            mapScene_->addEllipse(x + TILE_SIZE / 4.0, y + TILE_SIZE / 4.0, TILE_SIZE / 2.0, TILE_SIZE / 2.0, QPen(Qt::blue), QBrush(Qt::blue));

            auto* text = mapScene_->addText("");
            text->setHtml(QString("<span style='background-color:rgba(255,255,255,190); color:black; font-weight:bold;'>%1</span>").arg(QString::fromStdString(city.name)));
            text->setZValue(100); // 确保文字在最上层
            text->setPos(x, (y - 20 < 0) ? y : (y - 20)); // 防止旧存档坐标为0时文字跑出边界

            GameState cityState;
            if (db_.loadCity(city.id, cityState)) {
                const int army = cityState.militia + cityState.swordsmen + cityState.cavalry +
                                 cityState.archers + cityState.pikemen;
                if (army > 0) {
                    mapScene_->addRect(x + TILE_SIZE / 2.0 - 5, y + TILE_SIZE - 5, 10, 10, QPen(Qt::darkBlue), QBrush(Qt::darkBlue));
                    auto* atext = mapScene_->addText(QString("军%1").arg(army));
                    atext->setDefaultTextColor(Qt::darkBlue);
                    atext->setPos(x, y + TILE_SIZE);
                }
            }
        }
        // AI cities
        for (const auto& f : aiFactions_) {
            for (const auto& c : f.cities) {
                QColor color = c.alive ? Qt::red : Qt::gray;
                mapScene_->addEllipse(c.x, c.y, 16, 16, QPen(color), QBrush(color));
                auto* text = mapScene_->addText(c.name);
                text->setDefaultTextColor(color);
                text->setPos(c.x + 18, c.y - 4);
            }
        }

        for (const auto& f : aiFactions_) {
            int aliveCount = 0;
            int sumX = 0;
            int sumY = 0;
            for (const auto& c : f.cities) {
                if (!c.alive) continue;
                aliveCount++;
                sumX += c.x;
                sumY += c.y;
            }
            if (aliveCount <= 0) continue;
            const int totalArmy = f.militia + f.swordsmen + f.cavalry + f.archers + f.pikemen;
            if (totalArmy <= 0) continue;
            const int ax = sumX / aliveCount;
            const int ay = sumY / aliveCount + 20;
            QColor armyColor = f.atWar ? QColor(160, 0, 0) : QColor(120, 30, 30);
            mapScene_->addRect(ax, ay, 10, 10, QPen(armyColor), QBrush(armyColor));
            auto* atext = mapScene_->addText(QString("军%1").arg(totalArmy));
            atext->setDefaultTextColor(armyColor);
            atext->setPos(ax + 14, ay - 6);
        }

        // Active events (transfer / march)
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        for (const auto& ev : eventQueue_) {
            const double start = ev.payload.value("startTime").toDouble(ev.completionTime - 1);
            const double duration = ev.payload.value("duration").toDouble(1.0);
            if (duration <= 0.0) continue;
            double t = (static_cast<double>(now) - start) / duration;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;

            const double sx = ev.payload.value("srcX").toDouble();
            const double sy = ev.payload.value("srcY").toDouble();
            const double dx = ev.payload.value("dstX").toDouble();
            const double dy = ev.payload.value("dstY").toDouble();
            const double x = sx + (dx - sx) * t;
            const double y = sy + (dy - sy) * t;

            QColor color = Qt::yellow;
            QString label = "运";
            if (ev.type == GameEventType::March) {
                const bool siege = ev.payload.value("siege").toBool(false);
                color = siege ? QColor(160, 0, 0) : QColor(200, 60, 60);
                label = siege ? "攻" : "征";
            }

            mapScene_->addEllipse(x - 4, y - 4, 8, 8, QPen(color), QBrush(color));
            auto* eText = mapScene_->addText(label);
            eText->setDefaultTextColor(color);
            eText->setZValue(200);
            eText->setPos(x + 6, y - 8);
        }
    }

    void refreshDiplomacyUI() {
        const int currentDiploId = diploFactionCombo_->currentData().toInt();
        diploFactionCombo_->blockSignals(true);
        diploFactionCombo_->clear();
        for (int i = 0; i < aiFactions_.size(); ++i) {
            diploFactionCombo_->addItem(aiFactions_[i].name, i);
        }
        const int diploIdx = diploFactionCombo_->findData(currentDiploId);
        if (diploIdx >= 0) diploFactionCombo_->setCurrentIndex(diploIdx);
        diploFactionCombo_->blockSignals(false);
        const int currentBattleId = battleFactionCombo_->currentData().toInt();
        battleFactionCombo_->blockSignals(true);
        battleFactionCombo_->clear();
        for (int i = 0; i < aiFactions_.size(); ++i) {
            battleFactionCombo_->addItem(aiFactions_[i].name, i);
        }
        const int battleIdx = battleFactionCombo_->findData(currentBattleId);
        if (battleIdx >= 0) battleFactionCombo_->setCurrentIndex(battleIdx);
        battleFactionCombo_->blockSignals(false);

        const int idx = diploFactionCombo_->currentData().toInt();
        if (idx >= 0 && idx < aiFactions_.size()) {
            const auto& f = aiFactions_[idx];
            diploStatusLabel_->setText(QString("关系: %1 | 宣战状态: %2 | 城市数: %3")
                                           .arg(f.relation)
                                           .arg(f.atWar ? "已宣战" : "未宣战")
                                           .arg(std::count_if(f.cities.begin(), f.cities.end(), [](const AiCity& c){ return c.alive; })));
            diploTradeBtn_->setEnabled(!f.atWar);
            diploAidBtn_->setEnabled(!f.atWar);
            diploDemandBtn_->setEnabled(f.atWar || f.relation <= 10);
        } else {
            diploTradeBtn_->setEnabled(false);
            diploAidBtn_->setEnabled(false);
            diploDemandBtn_->setEnabled(false);
        }

        intelTable_->setRowCount(aiFactions_.size());
        for (int i = 0; i < aiFactions_.size(); ++i) {
            const auto& f = aiFactions_[i];
            intelTable_->setItem(i, 0, new QTableWidgetItem(f.name));
            QString timeStr = (f.lastSpyTime == 0) ? "-" : QDateTime::fromSecsSinceEpoch(f.lastSpyTime).toString("HH:mm:ss");
            intelTable_->setItem(i, 1, new QTableWidgetItem(timeStr));
            intelTable_->setItem(i, 2, new QTableWidgetItem(f.lastSpyInfo));
        }

        diploBribeBtn_->setToolTip("花费金币 3000，关系 +15");
        diploNegotiateBtn_->setToolTip("仅宣战时可用，进入和平谈判界面（可协商资源/停战）");
        diploMarriageBtn_->setToolTip("花费文化 2000，关系 +20");
        diploTradeBtn_->setToolTip("需已建道路，进入贸易谈判界面（宣战时不可用）");
        diploDeclareBtn_->setToolTip("对其宣战后可进行抢劫/攻城（AI不会主动宣战）");
        diploAidBtn_->setToolTip("花费粮 1000/木 800/石 600，关系 +12（宣战时不可用）");
        diploSpyBtn_->setToolTip("花费金币 800 + 文化 800，侦查军队与城市");
        diploDemandBtn_->setToolTip("花费文化 600，索取贡品并降低关系");
        refreshRoadTargets();
    }

    AiFaction* currentFaction() {
        const int idx = diploFactionCombo_->currentData().toInt();
        if (idx < 0 || idx >= aiFactions_.size()) return nullptr;
        return &aiFactions_[idx];
    }

    AiCity* pickAliveCity(AiFaction& f) {
        QVector<int> indices;
        for (int i = 0; i < f.cities.size(); ++i) {
            if (f.cities[i].alive) indices.push_back(i);
        }
        if (indices.isEmpty()) return nullptr;
        const int pick = indices[randInt(0, indices.size() - 1)];
        return &f.cities[pick];
    }

    void doBribe() {
        AiFaction* f = currentFaction();
        if (!f) return;
        const double cost = 3000.0;
        if (state_.gold < cost) { showInfo("金币不足，无法买通"); return; }
        state_.gold -= cost;
        f->relation = std::min(100, f->relation + 15);
        saveAiState();
        showInfo(QString("买通成功，与%1关系提升").arg(f->name));
    }

    void doNegotiate() {
        AiFaction* f = currentFaction();
        if (!f) return;
        if (!f->atWar) { showInfo("当前未宣战，无需和平谈判"); return; }

        NegotiationDialog dlg(this, NegotiationDialog::Peace, state_, *f, cities_,
                              playerPowerFromCounts(state_.militia, state_.swordsmen, state_.cavalry, state_.archers, state_.pikemen),
                              enemyPower(*f, false));
        if (dlg.exec() == QDialog::Accepted && dlg.success()) {
            state_.gold -= dlg.getPGold();
            state_.food -= dlg.getPFood();
            state_.wood -= dlg.getPWood();
            state_.stone -= dlg.getPStone();
            state_.metal -= dlg.getPMetal();
            state_.iron -= dlg.getPIron();
            state_.horses -= dlg.getPHorses();
            state_.population -= dlg.getPPop();
            f->gold -= dlg.getAGold();
            f->food -= dlg.getAFood();
            f->wood -= dlg.getAWood();
            f->stone -= dlg.getAStone();
            f->metal -= dlg.getAMetal();
            f->iron -= dlg.getAIron();
            f->horses -= dlg.getAHorses();
            f->population -= dlg.getAPop();

            // Transfer items to player
            state_.gold += dlg.getAGold();
            state_.food += dlg.getAFood();
            state_.wood += dlg.getAWood();
            state_.stone += dlg.getAStone();
            state_.metal += dlg.getAMetal();
            state_.iron += dlg.getAIron();
            state_.horses += dlg.getAHorses();
            state_.population += dlg.getAPop();
            // Transfer items to AI
            f->gold += dlg.getPGold();
            f->food += dlg.getPFood();
            f->wood += dlg.getPWood();
            f->stone += dlg.getPStone();
            f->metal += dlg.getPMetal();
            f->iron += dlg.getPIron();
            f->horses += dlg.getPHorses();
            f->population += dlg.getPPop();

            clampState(state_);
            f->population = std::max(0.0, f->population);

            // Handle cities (simplified: just transfer ownership name or remove from list/add to list)
            // A proper implementation would need DB ID swapping. For now, we simulate resources and peace.
            // In a full implementation, you would swap the city record ownership in DB.
            std::vector<QString> pGiven = dlg.getPCities();
            std::vector<QString> aGiven = dlg.getACities();
            if (!pGiven.empty() || !aGiven.empty()) {
                showInfo("领土变更功能暂仅支持资源交换。谈判达成，战争结束。");
            } else {
                showInfo("谈判达成，战争结束。");
            }

            f->atWar = false;
            f->relation = 0;
            saveAiState();
            refreshUI();
        }
    }

    void doMarriage() {
        AiFaction* f = currentFaction();
        if (!f) return;
        const double cost = 2000.0;
        if (state_.culture < cost) { showInfo("文化不足，无法和亲"); return; }
        state_.culture -= cost;
        f->relation = std::min(100, f->relation + 20);
        saveAiState();
        showInfo(QString("和亲完成，与%1关系大幅提升").arg(f->name));
    }

    void doTradeDeal() {
        AiFaction* f = currentFaction();
        if (!f) return;
        if (f->atWar) { showInfo("已宣战，无法贸易"); return; } 
        if (!hasAnyRoadFromCurrent()) { showInfo("未建立道路连接，无法贸易"); return; }

        NegotiationDialog dlg(this, NegotiationDialog::Trade, state_, *f, cities_, 0, 0);
        if (dlg.exec() == QDialog::Accepted && dlg.success()) {
            state_.gold -= dlg.getPGold();
            state_.food -= dlg.getPFood();
            state_.wood -= dlg.getPWood();
            state_.stone -= dlg.getPStone();
            state_.metal -= dlg.getPMetal();
            state_.iron -= dlg.getPIron();
            state_.horses -= dlg.getPHorses();
            state_.population -= dlg.getPPop();
            f->gold -= dlg.getAGold();
            f->food -= dlg.getAFood();
            f->wood -= dlg.getAWood();
            f->stone -= dlg.getAStone();
            f->metal -= dlg.getAMetal();
            f->iron -= dlg.getAIron();
            f->horses -= dlg.getAHorses();
            f->population -= dlg.getAPop();

            state_.gold += dlg.getAGold();
            state_.food += dlg.getAFood();
            state_.wood += dlg.getAWood();
            state_.stone += dlg.getAStone();
            state_.metal += dlg.getAMetal();
            state_.iron += dlg.getAIron();
            state_.horses += dlg.getAHorses();
            state_.population += dlg.getAPop();
            f->gold += dlg.getPGold();
            f->food += dlg.getPFood();
            f->wood += dlg.getPWood();
            f->stone += dlg.getPStone();
            f->metal += dlg.getPMetal();
            f->iron += dlg.getPIron();
            f->horses += dlg.getPHorses();
            f->population += dlg.getPPop();

            clampState(state_);
            f->population = std::max(0.0, f->population);

            f->relation = std::min(100, f->relation + 2);
            saveAiState();
            showInfo(QString("与%1贸易完成").arg(f->name));
        }
    }

    void doDeclareWar() {
        AiFaction* f = currentFaction();
        if (!f) return;
        if (f->atWar) { showInfo("已经宣战"); return; }
        f->atWar = true;
        f->relation = std::max(-100, f->relation - 40);
        saveAiState();
        showInfo(QString("已向%1宣战").arg(f->name));
    }

    void doAid() {
        AiFaction* f = currentFaction();
        if (!f) return;
        if (f->atWar) { showInfo("已宣战，无法援助"); return; }
        const double foodCost = 1000.0;
        const double woodCost = 800.0;
        const double stoneCost = 600.0;
        if (state_.food < foodCost || state_.wood < woodCost || state_.stone < stoneCost) {
            showInfo("资源不足，无法援助");
            return;
        }
        state_.food -= foodCost;
        state_.wood -= woodCost;
        state_.stone -= stoneCost;
        f->relation = std::min(100, f->relation + 12);
        saveAiState();
        showInfo(QString("援助%1完成，关系提升").arg(f->name));
    }

    void doDemandTribute() {
        AiFaction* f = currentFaction();
        if (!f) return;
        if (!f->atWar && f->relation > 10) {
            showInfo("关系过好，难以索贡");
            return;
        }
        const double cost = 600.0;
        if (state_.culture < cost) { showInfo("文化不足，无法施压索贡"); return; }
        state_.culture -= cost;
        const double lootGold = std::min(250.0, f->gold);
        const double lootFood = std::min(160.0, f->food);
        const double lootMetal = std::min(80.0, f->metal);
        state_.gold += lootGold;
        state_.food += lootFood;
        state_.metal += lootMetal;
        f->gold -= lootGold;
        f->food -= lootFood;
        f->metal -= lootMetal;
        if (AiCity* city = pickAliveCity(*f)) {
            city->gold = std::max(0.0, city->gold - lootGold);
            city->food = std::max(0.0, city->food - lootFood);
            city->metal = std::max(0.0, city->metal - lootMetal);
        }
        f->relation = std::max(-100, f->relation - 12);
        saveAiState();
        showInfo(QString("索贡成功，从%1获得物资").arg(f->name));
    }

    void doSpy() {
        AiFaction* f = currentFaction();
        if (!f) return;
        const double goldCost = 800.0;
        const double cultureCost = 800.0;
        if (state_.gold < goldCost || state_.culture < cultureCost) {
            showInfo("金币或文化不足，无法派遣间谍");
            return;
        }
        state_.gold -= goldCost;
        state_.culture -= cultureCost;
        QVector<AiCity> alive;
        for (const auto& c : f->cities) {
            if (c.alive) alive.push_back(c);
        }
        if (alive.isEmpty()) {
            showInfo("对方无存活城市可侦查");
            return;
        }
        const int pick = randInt(0, alive.size() - 1);
        const AiCity& c = alive[pick];
        
        QString report = QString("军力: 民%1 剑%2 骑%3 弓%4 枪%5 | 目标: %6 (防%7) | 储备: 金%8 粮%9")
            .arg(f->militia).arg(f->swordsmen).arg(f->cavalry).arg(f->archers).arg(f->pikemen)
            .arg(c.name).arg(c.defense).arg((int)c.gold).arg((int)c.food);
        f->lastSpyTime = QDateTime::currentSecsSinceEpoch();
        f->lastSpyInfo = report;
        saveAiState();
        refreshDiplomacyUI();
        showInfo(QString("间谍回报: %1").arg(report));
    }

    void doRecruit() {
        const int amount = recruitSpin_->value();
        const double goldCost = 3.2 * amount; // 2.0 + 1.2
        const double foodCost = 1.0 * amount;
        if (state_.gold < goldCost || state_.food < foodCost) {
            showInfo("资源不足，无法招募");
            return;
        }
        state_.gold -= goldCost;
        state_.food -= foodCost;
        state_.militia += amount;
        showInfo(QString("招募民兵 +%1").arg(amount));
    }

    void doTrainSword() {
        const int amount = trainSwordSpin_->value();
        if (state_.militaryTech <= 0) { showInfo("需要科技: 军事学"); return; }
        if (state_.militia < amount) { showInfo("民兵不足"); return; }
        const double goldCost = 6.5 * amount; // 5.0 + 1.5
        const double ironCost = 1.2 * amount;
        if (state_.gold < goldCost || state_.iron < ironCost) {
            showInfo("资源不足，无法训练剑兵");
            return;
        }
        state_.militia -= amount;
        state_.swordsmen += amount;
        state_.gold -= goldCost;
        state_.iron -= ironCost;
        showInfo(QString("训练剑兵 +%1").arg(amount));
    }

    void doTrainCav() {
        const int amount = trainCavSpin_->value();
        if (state_.cavalryTech <= 0) { showInfo("需要科技: 骑兵训练"); return; }
        if (state_.militia < amount) { showInfo("民兵不足"); return; }
        const double goldCost = 9.8 * amount; // 8.0 + 1.8
        const double horseCost = 1.0 * amount;
        if (state_.gold < goldCost || state_.horses < horseCost) {
            showInfo("资源不足，无法训练骑兵");
            return;
        }
        state_.militia -= amount;
        state_.cavalry += amount;
        state_.gold -= goldCost;
        state_.horses -= horseCost;
        showInfo(QString("训练骑兵 +%1").arg(amount));
    }

    void doTrainArcher() {
        const int amount = trainArcherSpin_->value();
        if (state_.archeryTech <= 0) { showInfo("需要科技: 弓术"); return; }
        if (state_.militia < amount) { showInfo("民兵不足"); return; }
        const double goldCost = 5.4 * amount; // 4.0 + 1.4
        const double woodCost = 0.8 * amount;
        if (state_.gold < goldCost || state_.wood < woodCost) {
            showInfo("资源不足，无法训练弓兵");
            return;
        }
        state_.militia -= amount;
        state_.archers += amount;
        state_.gold -= goldCost;
        state_.wood -= woodCost;
        showInfo(QString("训练弓兵 +%1").arg(amount));
    }

    void doTrainPike() {
        const int amount = trainPikeSpin_->value();
        if (state_.pikeTech <= 0) { showInfo("需要科技: 枪阵"); return; }
        if (state_.militia < amount) { showInfo("民兵不足"); return; }
        const double goldCost = 7.6 * amount; // 6.0 + 1.6
        const double ironCost = 1.1 * amount;
        if (state_.gold < goldCost || state_.iron < ironCost) {
            showInfo("资源不足，无法训练枪兵");
            return;
        }
        state_.militia -= amount;
        state_.pikemen += amount;
        state_.gold -= goldCost;
        state_.iron -= ironCost;
        showInfo(QString("训练枪兵 +%1").arg(amount));
    }

    double playerPowerFromCounts(int militia, int swordsmen, int cavalry, int archers, int pikemen, double morale = 1.0) const {
        double power = militia * 1.0 + swordsmen * 1.6 + cavalry * 2.2 +
                       archers * 1.3 + pikemen * 1.45;
        if (state_.militaryTech > 0) power *= 1.10;
        if (state_.armorTech > 0) power *= 1.05;
        if (state_.cavalryTech > 0) power *= 1.08;
        if (state_.archeryTech > 0) power *= 1.04;
        if (state_.pikeTech > 0) power *= 1.04;
        power *= morale;
        const double randFactor = 0.7 + rand01() * 0.6;
        return power * randFactor;
    }

    double enemyPower(const AiFaction& f, bool siege) const {
        double power = f.militia * 1.0 + f.swordsmen * 1.5 + f.cavalry * 2.0 +
                       f.archers * 1.2 + f.pikemen * 1.4;
        if (siege) {
            for (const auto& c : f.cities) {
                if (c.alive) power += c.defense;
            }
        } else {
            power *= 0.85;
        }
        const double randFactor = 0.7 + rand01() * 0.6;
        return power * randFactor;
    }

    double calculateMoraleWithSource([[maybe_unused]] const AiFaction& f, const AiCity* target, bool siege, const QPointF& srcPos) {
        double m = 1.0;
        
        // 1. Time/Distance
        if (target) {
            double dx = target->x - srcPos.x();
            double dy = target->y - srcPos.y();
            double dist = std::sqrt(dx*dx + dy*dy);
            // Decay: -0.05 per 1000 units
            m -= (dist / 1000.0) * 0.05;
        }

        // 2. Resources (Supplies)
        int totalTroops = state_.militia + state_.swordsmen + state_.cavalry + state_.archers + state_.pikemen;
        if (totalTroops > 0) {
             if (state_.food < totalTroops * 5.0) m -= 0.1;
             if (state_.gold < totalTroops * 2.0) m -= 0.1;
        }

        // 3. Numbers
        if (totalTroops > 500) m += 0.05;
        if (totalTroops > 2000) m += 0.1;

        // 4. Defense
        if (siege && target) {
            if (target->defense > 150) m -= 0.05;
        }

        // 5. Random
        m *= (0.9 + rand01() * 0.2);

        return std::max(0.1, m);
    }

    void doBattle(bool siege) {
        const int idx = battleFactionCombo_->currentData().toInt();
        if (idx < 0 || idx >= aiFactions_.size()) return;
        AiFaction& f = aiFactions_[idx];
        if (!f.atWar) {
            showInfo("未宣战，无法进攻");
            return;
        }
        if (siege && state_.siegeTech <= 0) {
            showInfo("需要科技: 攻城术");
            return;
        }

        const int mMil = marchMilitiaSpin_->value();
        const int mSword = marchSwordSpin_->value();
        const int mCav = marchCavSpin_->value();
        const int mArcher = marchArcherSpin_->value();
        const int mPike = marchPikeSpin_->value();
        const int totalMarch = mMil + mSword + mCav + mArcher + mPike;
        if (totalMarch <= 0) {
            showInfo("请选择出征兵力");
            return;
        }
        if (mMil > state_.militia || mSword > state_.swordsmen || mCav > state_.cavalry ||
            mArcher > state_.archers || mPike > state_.pikemen) {
            showInfo("出征兵力超过当前军队数量");
            return;
        }

        int targetCityIdx = -1;
        for (int cIdx = 0; cIdx < f.cities.size(); ++cIdx) {
            if (f.cities[cIdx].alive) { targetCityIdx = cIdx; break; }
        }
        if (targetCityIdx < 0) {
            showInfo("对方已无城池可攻");
            return;
        }

        state_.militia -= mMil;
        state_.swordsmen -= mSword;
        state_.cavalry -= mCav;
        state_.archers -= mArcher;
        state_.pikemen -= mPike;
        clampState(state_);
        state_.lastSavedAt = nowEpochSec();
        db_.saveCity(currentCityId_, state_);

        const QPointF srcPos = playerCityPixelPos(currentCityId_);
        const QPointF dstPos = aiCityPixelPos(idx, targetCityIdx);
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const int duration = marchTravelSeconds(srcPos, dstPos, siege);
        GameEvent ev;
        ev.type = GameEventType::March;
        ev.cityId = currentCityId_;
        ev.completionTime = now + duration;
        QJsonObject payload;
        payload["factionIdx"] = idx;
        payload["targetCityIdx"] = targetCityIdx;
        payload["siege"] = siege;
        payload["militia"] = mMil;
        payload["swordsmen"] = mSword;
        payload["cavalry"] = mCav;
        payload["archers"] = mArcher;
        payload["pikemen"] = mPike;
        payload["startTime"] = static_cast<double>(now);
        payload["duration"] = duration;
        payload["srcX"] = srcPos.x();
        payload["srcY"] = srcPos.y();
        payload["dstX"] = dstPos.x();
        payload["dstY"] = dstPos.y();
        payload["detail"] = QString("%1 -> %2(%3)")
                                .arg(siege ? "攻城" : "抢劫")
                                .arg(f.name)
                                .arg(f.cities[targetCityIdx].name);
        ev.payload = payload;
        eventQueue_.push_back(ev);
        saveEventQueue();
        showInfo(QString("军队已出征：%1，预计 %2 秒抵达").arg(payload["detail"].toString()).arg(duration));
    }

    void doSimulateSiege() {
        const int ourMil = simOurMilitiaSpin_->value();
        const int ourSwd = simOurSwordSpin_->value();
        const int ourCav = simOurCavSpin_->value();
        const int ourArc = simOurArcherSpin_->value();
        const int ourPike = simOurPikeSpin_->value();
        const int enMil = simEnemyMilitiaSpin_->value();
        const int enSwd = simEnemySwordSpin_->value();
        const int enCav = simEnemyCavSpin_->value();
        const int enArc = simEnemyArcherSpin_->value();
        const int enPike = simEnemyPikeSpin_->value();
        const int defense = simDefenseSpin_->value();
        const double morale = simMoraleSpin_->value();

        double ourPower = ourMil * 1.0 + ourSwd * 1.6 + ourCav * 2.2 + ourArc * 1.3 + ourPike * 1.45;
        ourPower *= morale;
        double enemyPower = enMil * 1.0 + enSwd * 1.5 + enCav * 2.0 + enArc * 1.2 + enPike * 1.4 + defense;
        const double randOur = 0.7 + rand01() * 0.6;
        const double randEnemy = 0.7 + rand01() * 0.6;
        ourPower *= randOur;
        enemyPower *= randEnemy;
        const bool win = ourPower >= enemyPower;
        const double diff = std::abs(ourPower - enemyPower);
        const int estLoss = static_cast<int>(std::ceil(diff / 6.0));

        simResultLabel_->setText(QString("模拟结果：%1 | 我方战力 %2 (士气x%7 随x%3) 对方战力 %4 (随x%5) | 预计损失 %6")
                                     .arg(win ? "攻城成功" : "攻城失败")
                                     .arg(QString::number(ourPower, 'f', 1))
                                     .arg(QString::number(randOur, 'f', 2))
                                     .arg(QString::number(enemyPower, 'f', 1))
                                     .arg(QString::number(randEnemy, 'f', 2))
                                     .arg(estLoss)
                                     .arg(QString::number(morale, 'f', 2)));
    }

    double nextCityCost() const {
        const int existing = static_cast<int>(cities_.size());
        return 50000.0 * std::pow(1.60, std::max(0, existing));
    }
    // ...


    void reloadCityList() {
        cities_ = db_.listCities();
        currentCityName_ = db_.cityName(currentCityId_);
        cityCombo_->blockSignals(true);
        cityCombo_->clear();
        for (const auto& city : cities_) {
            cityCombo_->addItem(QString::fromStdString(city.name), city.id);
        }
        const int idx = cityCombo_->findData(currentCityId_);
        if (idx >= 0) cityCombo_->setCurrentIndex(idx);
        cityCombo_->blockSignals(false);

        transferCityCombo_->blockSignals(true);
        transferCityCombo_->clear();
        for (const auto& city : cities_) {
            if (city.id == currentCityId_) continue;
            transferCityCombo_->addItem(QString::fromStdString(city.name), city.id);
        }
        if (transferCityCombo_->count() > 0) {
            transferCityCombo_->setCurrentIndex(0);
        }
        transferCityCombo_->blockSignals(false);

        refreshRoadTargets();

        cityCostLabel_->setText(QString("新城费用: %1 金币").arg(QString::number(nextCityCost(), 'f', 0)));
        renderMap();
        refreshTransferUI();
        refreshRoadUI();
    }

    void switchCity(int id) {
        if (id == currentCityId_) return;
        state_.lastSavedAt = nowEpochSec();
        db_.saveCity(currentCityId_, state_);
        currentCityId_ = id;
        db_.setActiveCityId(id);
        if (!db_.loadCity(id, state_)) {
            state_ = GameState();
        }
        state_.lastSavedAt = nowEpochSec();
        db_.saveCity(currentCityId_, state_);
        currentCityName_ = db_.cityName(currentCityId_);
        clampState(state_);
        showInfo(QString("已切换城市: %1").arg(QString::fromStdString(currentCityName_)));
        reloadCityList();
        refreshUI();
    }

    void createCity() {
        const double cost = nextCityCost();
        if (!spendCost(cost, 0.0, 0.0, 0.0, 0.0, 0.0)) {
            showInfo("金币不足，无法新建城市");
            return;
        }
        // Find a free spot
        QPoint spot(-1, -1);
        for (int i = 0; i < 100; ++i) { // Try 100 times
            int x = randInt(0, MAP_WIDTH - 1);
            int y = randInt(0, MAP_HEIGHT - 1);
            if (mapGrid_[x][y].terrain == TerrainType::Plain && mapGrid_[x][y].cityId == 0) {
                spot = {x, y};
                break;
            }
        }
        if (spot.x() == -1) { showInfo("地图上没有合适的建城地点"); return; }

        state_.lastSavedAt = nowEpochSec();
        db_.saveCity(currentCityId_, state_);

        GameState fresh;
        fresh.lastSavedAt = nowEpochSec();
        const int newId = db_.createCity("城市" + std::to_string(static_cast<int>(cities_.size()) + 1), fresh, spot.x(), spot.y());
        mapGrid_[spot.x()][spot.y()].cityId = newId;
        reloadCityList();
        switchCity(newId);
    }

    void renameCity() {
        const int id = cityCombo_ ? cityCombo_->currentData().toInt() : currentCityId_;
        if (id <= 0) {
            showInfo("请选择要重命名的城市");
            return;
        }
        const QString currentName = QString::fromStdString(db_.cityName(id));
        bool ok = false;
        const QString text = QInputDialog::getText(this, "重命名城市", "新城市名称：", QLineEdit::Normal, currentName, &ok);
        if (!ok) return;
        const QString trimmed = text.trimmed();
        if (trimmed.isEmpty()) {
            showInfo("城市名称不能为空");
            return;
        }
        db_.renameCity(id, trimmed.toStdString());
        if (id == currentCityId_) currentCityName_ = trimmed.toStdString();
        reloadCityList();
        refreshUI();
        showInfo(QString("城市已重命名为：%1").arg(trimmed));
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

    void updateAiEconomy(std::int64_t sec) {
        if (sec <= 0) return;
        const double dt = static_cast<double>(sec);
        for (auto& f : aiFactions_) {
            int aliveCount = 0;
            for (auto& c : f.cities) {
                if (!c.alive) continue;
                aliveCount++;
                c.gold += 0.30 * dt;
                c.food += 0.35 * dt;
                c.wood += 0.22 * dt;
                c.stone += 0.18 * dt;
                c.metal += 0.12 * dt;
                c.iron += 0.08 * dt;
                c.horses += 0.06 * dt;
                c.culture += 0.10 * dt;
            }
            if (aliveCount <= 0) continue;
            f.gold += 0.90 * aliveCount * dt;
            f.food += 1.10 * aliveCount * dt;
            f.wood += 0.70 * aliveCount * dt;
            f.stone += 0.55 * aliveCount * dt;
            f.metal += 0.35 * aliveCount * dt;
            f.iron += 0.25 * aliveCount * dt;
            f.horses += 0.20 * aliveCount * dt;
            f.population += 0.06 * aliveCount * dt;
        }
    }

    QString eventTargetText(const GameEvent& ev) {
        if (ev.type == GameEventType::Transfer) {
            const int targetId = ev.payload.value("targetId").toInt();
            return targetId > 0 ? QString::fromStdString(db_.cityName(targetId)) : "未知";
        }
        if (ev.type == GameEventType::March) {
            const int idx = ev.payload.value("factionIdx").toInt(-1);
            if (idx >= 0 && idx < aiFactions_.size()) {
                const int cityIdx = ev.payload.value("targetCityIdx").toInt(-1);
                if (cityIdx >= 0 && cityIdx < aiFactions_[idx].cities.size()) {
                    return aiFactions_[idx].name + "-" + aiFactions_[idx].cities[cityIdx].name;
                }
                return aiFactions_[idx].name;
            }
        }
        return QString::fromStdString(db_.cityName(ev.cityId));
    }

    QString eventDetailText(const GameEvent& ev) {
        if (ev.payload.contains("detail")) return ev.payload.value("detail").toString();
        return QString::fromUtf8(QJsonDocument(ev.payload).toJson(QJsonDocument::Compact));
    }

    void processEvents() {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        QVector<GameEvent> remainingEvents;
        bool changed = false;

        for (const auto& event : eventQueue_) {
            if (now >= event.completionTime) {
                applyEvent(event);
                changed = true;
            } else {
                remainingEvents.push_back(event);
            }
        }

        if (changed) {
            eventQueue_ = remainingEvents;
            refreshUI();
        }
    }

    void advanceAllCities(std::int64_t sec, bool atWarAny) {
        const auto cities = db_.listCities();
        for (const auto& city : cities) {
            if (city.id == currentCityId_) {
                const double happiness = calculateHappiness(state_, atWarAny, currentWeather_);
                const double happinessFactor = 0.7 + (happiness / 100.0) * 0.6;
                advanceTime(state_, sec, currentWeather_, happinessFactor);
                clampState(state_);
                continue;
            }
            GameState other;
            if (!db_.loadCity(city.id, other)) continue;
            const double happiness = calculateHappiness(other, atWarAny, currentWeather_);
            const double happinessFactor = 0.7 + (happiness / 100.0) * 0.6;
            advanceTime(other, sec, currentWeather_, happinessFactor);
            clampState(other);
            other.lastSavedAt = nowEpochSec();
            db_.saveCity(city.id, other);
        }
    }

    void applyEvent(const GameEvent& event) {
        switch(event.type) {
            case GameEventType::Recruit: {
                GameState targetState;
                if (!db_.loadCity(event.cityId, targetState)) return;
                const QString unitType = event.payload["unit"].toString();
                const int amount = event.payload["amount"].toInt();
                if (unitType == "Militia") targetState.militia += amount;
                // ... handle other unit types
                showInfo(QString("在 %1 的征兵完成: +%2 %3").arg(QString::fromStdString(db_.cityName(event.cityId))).arg(amount).arg(unitType));
                db_.saveCity(event.cityId, targetState);
                break;
            }
            case GameEventType::Transfer: {
                const int targetId = event.payload.value("targetId").toInt();
                if (targetId <= 0) return;
                GameState targetState;
                if (!db_.loadCity(targetId, targetState)) return;
                if (event.payload.contains("items")) {
                    const auto items = event.payload.value("items").toArray();
                    for (const auto& it : items) {
                        const auto obj = it.toObject();
                        const TransferResource r = static_cast<TransferResource>(obj.value("resource").toInt());
                        const int effectiveAmount = obj.value("effectiveAmount").toInt();
                        if (isSoldierResource(r)) {
                            addSoldierCount(targetState, r, effectiveAmount);
                        } else if (r == TransferResource::Population) {
                            targetState.population += static_cast<double>(effectiveAmount);
                        } else {
                            transferResourceRef(targetState, r) += static_cast<double>(effectiveAmount);
                        }
                    }
                } else {
                    const TransferResource r = static_cast<TransferResource>(event.payload.value("resource").toInt());
                    const int effectiveAmount = event.payload.value("effectiveAmount").toInt();
                    if (isSoldierResource(r)) {
                        addSoldierCount(targetState, r, effectiveAmount);
                    } else if (r == TransferResource::Population) {
                        targetState.population += static_cast<double>(effectiveAmount);
                    } else {
                        transferResourceRef(targetState, r) += static_cast<double>(effectiveAmount);
                    }
                }
                clampState(targetState);
                targetState.lastSavedAt = nowEpochSec();
                db_.saveCity(targetId, targetState);
                if (event.payload.contains("items")) {
                    showInfo(QString("组合运输抵达 -> %1")
                                 .arg(QString::fromStdString(db_.cityName(targetId))));
                } else {
                    const TransferResource r = static_cast<TransferResource>(event.payload.value("resource").toInt());
                    const int effectiveAmount = event.payload.value("effectiveAmount").toInt();
                    showInfo(QString("运输抵达：%1 x%2 -> %3")
                                 .arg(transferResourceName(r))
                                 .arg(effectiveAmount)
                                 .arg(QString::fromStdString(db_.cityName(targetId))));
                }
                break;
            }
            case GameEventType::March: {
                const int factionIdx = event.payload.value("factionIdx").toInt(-1);
                if (factionIdx < 0 || factionIdx >= aiFactions_.size()) return;
                AiFaction& f = aiFactions_[factionIdx];
                const bool siege = event.payload.value("siege").toBool(false);
                const int mMil = event.payload.value("militia").toInt();
                const int mSword = event.payload.value("swordsmen").toInt();
                const int mCav = event.payload.value("cavalry").toInt();
                const int mArcher = event.payload.value("archers").toInt();
                const int mPike = event.payload.value("pikemen").toInt();

                AiCity* targetCity = nullptr;
                const int targetCityIdx = event.payload.value("targetCityIdx").toInt(-1);
                if (targetCityIdx >= 0 && targetCityIdx < f.cities.size() && f.cities[targetCityIdx].alive) {
                    targetCity = &f.cities[targetCityIdx];
                } else {
                    targetCity = pickAliveCity(f);
                }
                if (!targetCity) {
                    showInfo(QString("情报：%1 已无可进攻城市").arg(f.name));
                    return;
                }

                const QPointF srcPos(event.payload.value("srcX").toDouble(), event.payload.value("srcY").toDouble());
                const double morale = calculateMoraleWithSource(f, targetCity, siege, srcPos);
                const double p = playerPowerFromCounts(mMil, mSword, mCav, mArcher, mPike, morale);
                const double e = enemyPower(f, siege);

                int lossMil = 0, lossSword = 0, lossCav = 0, lossArcher = 0, lossPike = 0;
                const bool win = (p >= e);
                if (!win) {
                    const int loss = static_cast<int>(std::ceil((e - p) / 5.0));
                    lossMil = std::min(mMil, loss);
                    lossSword = std::min(mSword, loss / 2);
                    lossCav = std::min(mCav, loss / 3);
                    lossArcher = std::min(mArcher, loss / 2);
                    lossPike = std::min(mPike, loss / 2);
                }

                GameState srcState;
                if (!db_.loadCity(event.cityId, srcState)) return;
                srcState.militia += (mMil - lossMil);
                srcState.swordsmen += (mSword - lossSword);
                srcState.cavalry += (mCav - lossCav);
                srcState.archers += (mArcher - lossArcher);
                srcState.pikemen += (mPike - lossPike);

                if (win) {
                    if (siege) {
                        targetCity->alive = false;
                        srcState.gold += 600;
                        srcState.wood += 200;
                        srcState.stone += 200;
                        srcState.metal += 120;
                        GameState newCity;
                        newCity.gold = std::max(200.0, targetCity->gold);
                        newCity.food = std::max(150.0, targetCity->food);
                        newCity.wood = std::max(120.0, targetCity->wood);
                        newCity.stone = std::max(100.0, targetCity->stone);
                        newCity.metal = std::max(60.0, targetCity->metal);
                        newCity.iron = std::max(40.0, targetCity->iron);
                        newCity.horses = std::max(25.0, targetCity->horses);
                        newCity.culture = std::max(20.0, targetCity->culture);
                        newCity.population = 8.0;
                        newCity.housingLevel = 1;
                        newCity.farmLevel = 1;
                        newCity.workshopLevel = 1;
                        newCity.granaryLevel = 1;
                        newCity.lastSavedAt = nowEpochSec();
                        const std::string outpostName = "据点-" + targetCity->name.toStdString();
                        const int newId = db_.createCity(outpostName, newCity, targetCity->gridX, targetCity->gridY);
                        mapGrid_[targetCity->gridX][targetCity->gridY].cityId = newId;
                        saveMap();
                        reloadCityList();
                        showInfo(QString("攻城成功，夺取%1的城池，并建立新据点").arg(targetCity->name));
                    } else {
                        const double lootGold = std::min(400.0, f.gold);
                        const double lootFood = std::min(300.0, f.food);
                        const double lootWood = std::min(200.0, f.wood);
                        srcState.gold += lootGold;
                        srcState.food += lootFood;
                        srcState.wood += lootWood;
                        f.gold -= lootGold;
                        f.food -= lootFood;
                        f.wood -= lootWood;
                        targetCity->gold = std::max(0.0, targetCity->gold - lootGold);
                        targetCity->food = std::max(0.0, targetCity->food - lootFood);
                        targetCity->wood = std::max(0.0, targetCity->wood - lootWood);
                        showInfo(QString("抢劫成功，从%1夺得资源").arg(f.name));
                    }
                } else {
                    showInfo(QString("战斗失利 (军心: %1)，军队损失").arg(QString::number(morale, 'f', 2)));
                }

                clampState(srcState);
                srcState.lastSavedAt = nowEpochSec();
                db_.saveCity(event.cityId, srcState);
                if (event.cityId == currentCityId_) {
                    state_ = srcState;
                }
                saveAiState();
                break;
            }
        }
        if (event.cityId == currentCityId_) db_.loadCity(currentCityId_, state_);
    }

    void stepAndRefresh(std::int64_t sec, bool persistNow = true) {
        bool atWarAny = false;
        for (const auto& f : aiFactions_) {
            if (f.atWar) { atWarAny = true; break; }
        }
        advanceAllCities(sec, atWarAny);
        stepWeather(sec);
        updateAiEconomy(sec);

        // AI Expansion
        if (!aiFactions_.isEmpty()) {
            // Approx 10 mins (600s) add one city. Chance per second = 1/600.
            if (rand01() < (static_cast<double>(sec) / 600.0)) {
                int fIdx = randInt(0, aiFactions_.size() - 1);
                AiFaction& f = aiFactions_[fIdx];
                AiCity c;
                c.name = QString("%1-新扩%2").arg(f.name).arg(f.cities.size() + 1);
                c.x = randInt(200, 1800);
                c.y = randInt(100, 1000);
                c.defense = 120 + randInt(0, 50);
                f.cities.push_back(c);
                saveAiState();
                showInfo(QString("情报：%1扩张了新的城市").arg(f.name));
            }
        }
        // Approx 1 hour (3600s) add one faction. Chance per second = 1/3600.
        if (rand01() < (static_cast<double>(sec) / 3600.0)) {
            AiFaction f;
            f.name = QString("新势力-%1").arg(aiFactions_.size() + 1);
            f.gold = 3000;
            f.food = 3000;
            AiCity c;
            c.name = f.name + "主城";
            c.x = randInt(200, 1800);
            c.y = randInt(100, 1000);
            c.defense = 150;
            f.cities.push_back(c);
            aiFactions_.push_back(f);
            refreshDiplomacyUI();
            showInfo(QString("情报：新势力%1登场").arg(f.name));
        }

        warRaidTimerSec_ += static_cast<int>(sec);
        if (warRaidTimerSec_ >= 30) {
            warRaidTimerSec_ = 0;
            for (auto& f : aiFactions_) {
                if (!f.atWar) continue;
                const double defenseEffect = 1.0 + state_.wallLevel * 0.25;
                const double raidChance = 0.18 / defenseEffect;
                if (rand01() < raidChance) {
                    const double lossGold = std::min(200.0, state_.gold);
                    const double lossFood = std::min(160.0, state_.food);
                    state_.gold -= lossGold;
                    state_.food -= lossFood;
                    showInfo(QString("%1发起袭扰，损失资源").arg(f.name));
                    break;
                }
            }
        }
        processEvents();
        saveAiState();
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
        db_.saveCity(currentCityId_, state_);
        saveEventQueue();
        saveMap();
        if (!msg.isEmpty()) eventLabel_->setText(msg);
    }

    void refreshUI() {
        clampState(state_);
        bool atWarAny = false;
        for (const auto& f : aiFactions_) {
            if (f.atWar) { atWarAny = true; break; }
        }
        const double happiness = calculateHappiness(state_, atWarAny, currentWeather_);
        const double happinessFactor = 0.7 + (happiness / 100.0) * 0.6;
        Rates r = calculateRates(state_, currentWeather_, happinessFactor);
        Database::Totals totals = db_.aggregateTotals();

        goldLabel_->setText(QString::number(state_.gold, 'f', 2));
        foodLabel_->setText(QString::number(state_.food, 'f', 2));
        scienceLabel_->setText(QString::number(state_.science, 'f', 2));
        woodLabel_->setText(QString::number(state_.wood, 'f', 2));
        stoneLabel_->setText(QString::number(state_.stone, 'f', 2));
        cultureLabel_->setText(QString::number(state_.culture, 'f', 2));
        metalLabel_->setText(QString::number(state_.metal, 'f', 2));
        faithLabel_->setText(QString::number(state_.faith, 'f', 2));
        ironLabel_->setText(QString::number(state_.iron, 'f', 2));
        horsesLabel_->setText(QString::number(state_.horses, 'f', 2));
        saltLabel_->setText(QString::number(state_.salt, 'f', 2));
        clothLabel_->setText(QString::number(state_.cloth, 'f', 2));
        QString popText = QString("%1 / %2").arg(QString::number(state_.population, 'f', 2)).arg(housingCapacity(state_));
        if (state_.population > 0.0 && state_.food <= 0.0) {
            popText += QString(" | 断粮计时 %1/60 秒").arg(QString::number(state_.starvationSeconds, 'f', 1));
        }
        populationLabel_->setText(popText);
        weatherLabel_->setText(QString("%1 (%2秒)")
                                   .arg(weatherName(currentWeather_))
                                   .arg(weatherRemainingSec_));
        happinessLabel_->setText(QString("%1 / 100 (效率 x%2)")
                                     .arg(QString::number(happiness, 'f', 1))
                                     .arg(QString::number(happinessFactor, 'f', 2)));

        const bool showMetal = unlockedMetalResource(state_);
        const bool showFaith = unlockedFaithResource(state_);
        const bool showIron = unlockedIronResource(state_);
        const bool showHorses = unlockedHorsesResource(state_);
        const bool showSalt = unlockedSaltResource(state_);
        const bool showCloth = unlockedClothResource(state_);

        QStringList rateParts;
        rateParts << QString("金 %1/s").arg(QString::number(r.goldPerSec, 'f', 2))
                  << QString("粮 %1/s").arg(QString::number(r.foodPerSec, 'f', 2))
                  << QString("科 %1/s").arg(QString::number(r.sciencePerSec, 'f', 2))
                  << QString("木 %1/s").arg(QString::number(r.woodPerSec, 'f', 2))
                  << QString("石 %1/s").arg(QString::number(r.stonePerSec, 'f', 2))
                  << QString("文 %1/s").arg(QString::number(r.culturePerSec, 'f', 2));
        if (showMetal) rateParts << QString("金属 %1/s").arg(QString::number(r.metalPerSec, 'f', 2));
        if (showFaith) rateParts << QString("信仰 %1/s").arg(QString::number(r.faithPerSec, 'f', 2));
        if (showIron) rateParts << QString("铁 %1/s").arg(QString::number(r.ironPerSec, 'f', 2));
        if (showHorses) rateParts << QString("马 %1/s").arg(QString::number(r.horsesPerSec, 'f', 2));
        if (showSalt) rateParts << QString("盐 %1/s").arg(QString::number(r.saltPerSec, 'f', 2));
        if (showCloth) rateParts << QString("布 %1/s").arg(QString::number(r.clothPerSec, 'f', 2));
        rateParts << QString("人口 %1/s").arg(QString::number(r.populationPerSec, 'f', 3));
        ratesLabel_->setText(rateParts.join(" "));

        jobsLabel_->setText(QString("农夫 %1 | 工匠 %2 | 学者 %3 | 官员 %4 | 闲置 %5")
                                .arg(state_.farmers)
                                .arg(state_.craftsmen)
                                .arg(state_.researchers)
                                .arg(state_.administrators)
                                .arg(availableWorkers(state_)));
        soldiersLabel_->setText(QString("民兵 %1 | 剑兵 %2 | 骑兵 %3 | 弓兵 %4 | 枪兵 %5")
                                    .arg(state_.militia)
                                    .arg(state_.swordsmen)
                                    .arg(state_.cavalry)
                                    .arg(state_.archers)
                                    .arg(state_.pikemen));
        if (metalRowLabel_) metalRowLabel_->setVisible(showMetal);
        metalLabel_->setVisible(showMetal);
        if (faithRowLabel_) faithRowLabel_->setVisible(showFaith);
        faithLabel_->setVisible(showFaith);
        if (ironRowLabel_) ironRowLabel_->setVisible(showIron);
        ironLabel_->setVisible(showIron);
        if (horsesRowLabel_) horsesRowLabel_->setVisible(showHorses);
        horsesLabel_->setVisible(showHorses);
        if (saltRowLabel_) saltRowLabel_->setVisible(showSalt);
        saltLabel_->setVisible(showSalt);
        if (clothRowLabel_) clothRowLabel_->setVisible(showCloth);
        clothLabel_->setVisible(showCloth);

        upkeepLabel_->setText(QString("军队维护: 金币 -%1/s, 粮食 -%2/s")
            .arg(QString::number(state_.militia * 0.5/60.0 + state_.swordsmen * 0.9/60.0 + state_.cavalry * 1.25/60.0 + state_.archers * 0.8/60.0 + state_.pikemen * 0.85/60.0, 'f', 3))
            .arg(QString::number(state_.militia * 1.0/60.0 + state_.swordsmen * 1.8/60.0 + state_.cavalry * 2.5/60.0 + state_.archers * 1.6/60.0 + state_.pikemen * 1.7/60.0, 'f', 3)));

        eventTable_->setRowCount(eventQueue_.size());
        for (int i = 0; i < eventQueue_.size(); ++i) {
            const auto& ev = eventQueue_[i];
            QString typeStr = "未知";
            if (ev.type == GameEventType::Recruit) typeStr = "征兵";
            else if (ev.type == GameEventType::Transfer) typeStr = "运输";
            else if (ev.type == GameEventType::March) typeStr = "行军";
            eventTable_->setItem(i, 0, new QTableWidgetItem(typeStr));
            eventTable_->setItem(i, 1, new QTableWidgetItem(eventTargetText(ev)));
            eventTable_->setItem(i, 2, new QTableWidgetItem(eventDetailText(ev)));
            eventTable_->setItem(i, 3, new QTableWidgetItem(QString::number(ev.completionTime - QDateTime::currentSecsSinceEpoch())));
        }
        refreshRoadUI();

        const bool editingJobs = farmerSpin_->hasFocus() || craftsmanSpin_->hasFocus() ||
                                 researcherSpin_->hasFocus() || adminSpin_->hasFocus();
        if (!editingJobs) {
            farmerSpin_->setValue(state_.farmers);
            craftsmanSpin_->setValue(state_.craftsmen);
            researcherSpin_->setValue(state_.researchers);
            adminSpin_->setValue(state_.administrators);
        }
        const int policyIdx = militaryPolicyCombo_->findData(state_.militaryPolicy);
        if (policyIdx >= 0 && policyIdx != militaryPolicyCombo_->currentIndex()) {
            militaryPolicyCombo_->setCurrentIndex(policyIdx);
        }

        victoryLabel_->setText(QString("全城合计 | 城市%1/100 | 金%2/1000w 粮%3/600w 科%4/300w 木%5/200w 石%6/180w 文%7/150w 金属%8/120w 信仰%9/100w 布%10/90w 人口%11/150k")
                                   .arg(totals.cityCount)
                                   .arg(static_cast<int>(totals.gold))
                                   .arg(static_cast<int>(totals.food))
                                   .arg(static_cast<int>(totals.science))
                                   .arg(static_cast<int>(totals.wood))
                                   .arg(static_cast<int>(totals.stone))
                                   .arg(static_cast<int>(totals.culture))
                                   .arg(static_cast<int>(totals.metal))
                                   .arg(static_cast<int>(totals.faith))
                                   .arg(static_cast<int>(totals.cloth))
                                   .arg(static_cast<int>(totals.population)));

        const bool farmUnlocked = unlockedFarm(state_);
        const bool workshopUnlocked = unlockedWorkshop(state_);
        const bool academyUnlocked = unlockedAcademy(state_);
        const bool granaryUnlocked = unlockedGranary(state_);
        const bool lumberUnlocked = unlockedLumberyard(state_);
        const bool quarryUnlocked = unlockedQuarry(state_);
        const bool marketUnlocked = unlockedMarket(state_);
        const bool uniUnlocked = unlockedUniversity(state_);
        const bool theaterUnlocked = unlockedTheater(state_);
        const bool foundryUnlocked = unlockedFoundry(state_);
        const bool shrineUnlocked = unlockedShrine(state_);
        const bool saltworksUnlocked = unlockedSaltworks(state_);
        const bool textileUnlocked = unlockedTextile(state_);

        farmBtn_->setEnabled(farmUnlocked);
        workshopBtn_->setEnabled(workshopUnlocked);
        academyBtn_->setEnabled(academyUnlocked);
        marketBtn_->setEnabled(marketUnlocked);
        universityBtn_->setEnabled(uniUnlocked);
        granaryBtn_->setEnabled(granaryUnlocked);
        lumberyardBtn_->setEnabled(lumberUnlocked);
        quarryBtn_->setEnabled(quarryUnlocked);
        theaterBtn_->setEnabled(theaterUnlocked);
        foundryBtn_->setEnabled(foundryUnlocked);
        shrineBtn_->setEnabled(shrineUnlocked);
        saltworksBtn_->setEnabled(saltworksUnlocked);
        textileBtn_->setEnabled(textileUnlocked);
        wallBtn_->setEnabled(true);

        farmBtn_->setVisible(farmUnlocked || state_.farmLevel > 0);
        workshopBtn_->setVisible(workshopUnlocked || state_.workshopLevel > 0);
        academyBtn_->setVisible(academyUnlocked || state_.academyLevel > 0);
        marketBtn_->setVisible(marketUnlocked || state_.marketLevel > 0);
        universityBtn_->setVisible(uniUnlocked || state_.universityLevel > 0);
        granaryBtn_->setVisible(granaryUnlocked || state_.granaryLevel > 0);
        lumberyardBtn_->setVisible(lumberUnlocked || state_.lumberyardLevel > 0);
        quarryBtn_->setVisible(quarryUnlocked || state_.quarryLevel > 0);
        theaterBtn_->setVisible(theaterUnlocked || state_.theaterLevel > 0);
        foundryBtn_->setVisible(foundryUnlocked || state_.foundryLevel > 0);
        shrineBtn_->setVisible(shrineUnlocked || state_.shrineLevel > 0);
        saltworksBtn_->setVisible(saltworksUnlocked || state_.saltworksLevel > 0);
        textileBtn_->setVisible(textileUnlocked || state_.textileLevel > 0);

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
        foundryBtn_->setToolTip(buildingTooltip("铸造厂", state_.foundryLevel,
            buildingCost(320, 1.45, state_.foundryLevel), buildingCost(110, 1.45, state_.foundryLevel), buildingCost(140, 1.45, state_.foundryLevel), 0,
            "提供金属资源，并提升工匠的金属产出", "需要科技: 冶金术"));
        shrineBtn_->setToolTip(buildingTooltip("神庙", state_.shrineLevel,
            buildingCost(280, 1.43, state_.shrineLevel), buildingCost(90, 1.43, state_.shrineLevel), buildingCost(110, 1.43, state_.shrineLevel), buildingCost(40, 1.43, state_.shrineLevel),
            "提供信仰资源，并提升文化产出", "需要科技: 神学"));
        saltworksBtn_->setToolTip(buildingTooltip("盐田", state_.saltworksLevel,
            buildingCost(210, 1.40, state_.saltworksLevel), buildingCost(65, 1.40, state_.saltworksLevel), buildingCost(40, 1.40, state_.saltworksLevel), 0,
            "提供盐资源，并略微提升幸福度", "需要科技: 制盐术"));
        textileBtn_->setToolTip(buildingTooltip("纺织坊", state_.textileLevel,
            buildingCost(240, 1.42, state_.textileLevel), buildingCost(85, 1.42, state_.textileLevel), buildingCost(60, 1.42, state_.textileLevel), 0,
            "提供布料资源，并略微提升文化产出", "需要科技: 纺织术"));
        wallBtn_->setToolTip(buildingTooltip("城墙", state_.wallLevel,
            buildingCost(150, 1.45, state_.wallLevel), 0, buildingCost(100, 1.45, state_.wallLevel), 0,
            "提升城市防御，降低敌方袭扰成功率", "无"));

        agricultureTechBtn_->setEnabled(state_.agricultureTech == 0);
        industryTechBtn_->setEnabled(state_.industryTech == 0 && canResearchCrafts(state_));
        governanceTechBtn_->setEnabled(state_.governanceTech == 0 && canResearchMasonry(state_));
        educationTechBtn_->setEnabled(state_.educationTech == 0 && canResearchEducation(state_));
        commerceTechBtn_->setEnabled(state_.commerceTech == 0 && canResearchCommerce(state_));
        urbanPlanningTechBtn_->setEnabled(state_.urbanPlanningTech == 0 && canResearchUrbanPlanning(state_));
        civilServiceTechBtn_->setEnabled(state_.civilServiceTech == 0 && canResearchCivilService(state_));
        cultureTechBtn_->setEnabled(state_.cultureTech == 0 && canResearchCulture(state_));
        sanitationTechBtn_->setEnabled(state_.sanitationTech == 0 && canResearchPublicHealth(state_));
        metallurgyTechBtn_->setEnabled(state_.metallurgyTech == 0 && canResearchMetallurgy(state_));
        theologyTechBtn_->setEnabled(state_.theologyTech == 0 && canResearchTheology(state_));
        engineeringTechBtn_->setEnabled(state_.engineeringTech == 0 && canResearchEngineering(state_));
        navigationTechBtn_->setEnabled(state_.navigationTech == 0 && canResearchNavigation(state_));
        philosophyTechBtn_->setEnabled(state_.philosophyTech == 0 && canResearchPhilosophy(state_));
        logisticsTechBtn_->setEnabled(state_.logisticsTech == 0 && canResearchLogistics(state_));
        militaryTechBtn_->setEnabled(state_.militaryTech == 0 && canResearchMilitary(state_));
        cavalryTechBtn_->setEnabled(state_.cavalryTech == 0 && canResearchCavalry(state_));
        armorTechBtn_->setEnabled(state_.armorTech == 0 && canResearchArmor(state_));
        siegeTechBtn_->setEnabled(state_.siegeTech == 0 && canResearchSiege(state_));
        archeryTechBtn_->setEnabled(state_.archeryTech == 0 && canResearchArchery(state_));
        pikeTechBtn_->setEnabled(state_.pikeTech == 0 && canResearchPike(state_));
        saltTechBtn_->setEnabled(state_.saltTech == 0 && canResearchSaltTech(state_));
        bankingTechBtn_->setEnabled(state_.bankingTech == 0 && canResearchBankingTech(state_));
        textileTechBtn_->setEnabled(state_.textileTech == 0 && canResearchTextileTech(state_));

        agricultureTechBtn_->setVisible(true);
        industryTechBtn_->setVisible(state_.industryTech > 0 || canResearchCrafts(state_));
        governanceTechBtn_->setVisible(state_.governanceTech > 0 || canResearchMasonry(state_));
        educationTechBtn_->setVisible(state_.educationTech > 0 || canResearchEducation(state_));
        commerceTechBtn_->setVisible(state_.commerceTech > 0 || canResearchCommerce(state_));
        urbanPlanningTechBtn_->setVisible(state_.urbanPlanningTech > 0 || canResearchUrbanPlanning(state_));
        civilServiceTechBtn_->setVisible(state_.civilServiceTech > 0 || canResearchCivilService(state_));
        cultureTechBtn_->setVisible(state_.cultureTech > 0 || canResearchCulture(state_));
        sanitationTechBtn_->setVisible(state_.sanitationTech > 0 || canResearchPublicHealth(state_));
        metallurgyTechBtn_->setVisible(state_.metallurgyTech > 0 || canResearchMetallurgy(state_));
        theologyTechBtn_->setVisible(state_.theologyTech > 0 || canResearchTheology(state_));
        engineeringTechBtn_->setVisible(state_.engineeringTech > 0 || canResearchEngineering(state_));
        navigationTechBtn_->setVisible(state_.navigationTech > 0 || canResearchNavigation(state_));
        philosophyTechBtn_->setVisible(state_.philosophyTech > 0 || canResearchPhilosophy(state_));
        logisticsTechBtn_->setVisible(state_.logisticsTech > 0 || canResearchLogistics(state_));
        militaryTechBtn_->setVisible(state_.militaryTech > 0 || canResearchMilitary(state_));
        cavalryTechBtn_->setVisible(state_.cavalryTech > 0 || canResearchCavalry(state_));
        armorTechBtn_->setVisible(state_.armorTech > 0 || canResearchArmor(state_));
        siegeTechBtn_->setVisible(state_.siegeTech > 0 || canResearchSiege(state_));
        archeryTechBtn_->setVisible(state_.archeryTech > 0 || canResearchArchery(state_));
        pikeTechBtn_->setVisible(state_.pikeTech > 0 || canResearchPike(state_));
        saltTechBtn_->setVisible(state_.saltTech > 0 || canResearchSaltTech(state_));
        bankingTechBtn_->setVisible(state_.bankingTech > 0 || canResearchBankingTech(state_));
        textileTechBtn_->setVisible(state_.textileTech > 0 || canResearchTextileTech(state_));

        agricultureTechBtn_->setToolTip(techTooltip("农耕", state_.agricultureTech, 90, 0, 0, 0, "粮食产出 +15%，解锁农田/粮仓", "无"));
        industryTechBtn_->setToolTip(techTooltip("手工业", state_.industryTech, 135, 0, 0, 0, "金币 +10%，木材 +15%，解锁工坊/伐木场", "前置: 农耕"));
        governanceTechBtn_->setToolTip(techTooltip("石工学", state_.governanceTech, 210, 0, 60, 0, "石材 +20%，解锁采石场", "前置: 手工业"));
        educationTechBtn_->setToolTip(techTooltip("教育学", state_.educationTech, 160, 0, 0, 0, "科技产出 +15%，解锁学院", "前置: 农耕"));
        commerceTechBtn_->setToolTip(techTooltip("商贸学", state_.commerceTech, 240, 0, 0, 0, "金币 +15%，文化 +10%，解锁市场", "前置: 手工业"));
        urbanPlanningTechBtn_->setToolTip(techTooltip("城市规划", state_.urbanPlanningTech, 360, 0, 120, 0, "全局产出 +10%，人口上限 +60，解锁大学", "前置: 石工学 + 教育学"));
        civilServiceTechBtn_->setToolTip(techTooltip("官僚制度", state_.civilServiceTech, 430, 0, 0, 95, "文化 +20%，金币 +8%", "前置: 城市规划 + 商贸学"));
        cultureTechBtn_->setToolTip(techTooltip("文化研究", state_.cultureTech, 300, 65, 0, 0, "文化 +30%，科技 +10%，解锁剧院", "前置: 教育学"));
        sanitationTechBtn_->setToolTip(techTooltip("公共卫生", state_.sanitationTech, 560, 0, 0, 220, "降低粮食消耗并提高人口增长", "前置: 官僚制度 + 文化研究"));
        metallurgyTechBtn_->setToolTip(techTooltip("冶金术", state_.metallurgyTech, 420, 120, 140, 0, "金属 +35%，解锁铸造厂", "前置: 石工学"));
        theologyTechBtn_->setToolTip(techTooltip("神学", state_.theologyTech, 180, 0, 60, 180, "信仰 +40%，文化 +10%，解锁神庙", "前置: 文化研究"));
        engineeringTechBtn_->setToolTip(techTooltip("工程学", state_.engineeringTech, 520, 140, 160, 0, "石材 +10%，金属 +10%", "前置: 冶金术"));
        navigationTechBtn_->setToolTip(techTooltip("航运学", state_.navigationTech, 480, 90, 120, 60, "金币 +12%，粮食 +5%", "前置: 城市规划 + 商贸学"));
        philosophyTechBtn_->setToolTip(techTooltip("哲学", state_.philosophyTech, 360, 0, 80, 120, "文化 +15%，科技 +8%", "前置: 文化研究 + 教育学"));
        logisticsTechBtn_->setToolTip(techTooltip("物流学", state_.logisticsTech, 620, 160, 180, 100, "木材 +8%，石材 +8%，人口粮耗降低", "前置: 工程学 + 商贸学"));
        militaryTechBtn_->setToolTip(techTooltip("军事学", state_.militaryTech, 520, 80, 120, 60, "军资 +20%，解锁军队训练", "前置: 石工学 + 教育学"));
        cavalryTechBtn_->setToolTip(techTooltip("骑兵训练", state_.cavalryTech, 380, 0, 60, 40, "战马产出 +15%，解锁骑兵训练", "前置: 军事学 + 战马储备"));
        armorTechBtn_->setToolTip(techTooltip("铸甲术", state_.armorTech, 560, 140, 160, 0, "铁矿 +10%", "前置: 冶金术 + 工程学"));
        siegeTechBtn_->setToolTip(techTooltip("攻城术", state_.siegeTech, 680, 160, 200, 0, "攻城成功率提升", "前置: 军事学 + 工程学"));
        archeryTechBtn_->setToolTip(techTooltip("弓术", state_.archeryTech, 420, 120, 60, 0, "解锁弓兵训练", "前置: 军事学"));
        pikeTechBtn_->setToolTip(techTooltip("枪阵", state_.pikeTech, 520, 140, 120, 0, "解锁枪兵训练，铁矿 +5%", "前置: 军事学 + 冶金术"));
        saltTechBtn_->setToolTip(techTooltip("制盐术", state_.saltTech, 360, 80, 60, 0, "盐产出 +25%，解锁盐田", "前置: 冶金术/石工学"));
        bankingTechBtn_->setToolTip(techTooltip("货币改革", state_.bankingTech, 520, 0, 100, 80, "金币 +8%", "前置: 商贸学 + 哲学"));
        textileTechBtn_->setToolTip(techTooltip("纺织术", state_.textileTech, 420, 90, 80, 0, "布料产出 +30%，解锁纺织坊", "前置: 手工业 + 文化研究"));

        refreshPoliticsUI();
        refreshResourceCombos();
        refreshTradeUI();
        refreshTransferUI();
        renderMap();
        refreshDiplomacyUI();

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
            gatherFoodBtn_->setToolTip("人口为 0 时可手动采集");
            gatherGoldBtn_->setToolTip("人口为 0 时可手动采集");
            gatherScienceBtn_->setToolTip("人口为 0 时可手动采集");
        }

        setWindowTitle(QString("文明经营 (Qt) - 城市: %1 - 政治通胀 x%2")
                           .arg(QString::fromStdString(currentCityName_))
                           .arg(QString::number(politicsInflation(state_), 'f', 2)));
        if (checkVictoryTotals(totals)) {
            eventLabel_->setText("恭喜通关：文明已达到最终目标");
        }
        persist("");
    }

    void showInfo(const QString& text) {
        eventLabel_->setText(text);
    }

    QJsonObject stateToJson(const GameState& s) const {
        QJsonObject obj;
        obj["gold"] = s.gold;
        obj["food"] = s.food;
        obj["science"] = s.science;
        obj["wood"] = s.wood;
        obj["stone"] = s.stone;
        obj["culture"] = s.culture;
        obj["metal"] = s.metal;
        obj["faith"] = s.faith;
        obj["iron"] = s.iron;
        obj["horses"] = s.horses;
    obj["salt"] = s.salt;
    obj["cloth"] = s.cloth;
        obj["population"] = s.population;
        obj["farmers"] = s.farmers;
        obj["craftsmen"] = s.craftsmen;
        obj["researchers"] = s.researchers;
        obj["administrators"] = s.administrators;
        obj["militia"] = s.militia;
        obj["swordsmen"] = s.swordsmen;
        obj["cavalry"] = s.cavalry;
        obj["archers"] = s.archers;
        obj["pikemen"] = s.pikemen;
        obj["farmLevel"] = s.farmLevel;
        obj["workshopLevel"] = s.workshopLevel;
        obj["academyLevel"] = s.academyLevel;
        obj["marketLevel"] = s.marketLevel;
        obj["housingLevel"] = s.housingLevel;
        obj["universityLevel"] = s.universityLevel;
        obj["granaryLevel"] = s.granaryLevel;
        obj["lumberyardLevel"] = s.lumberyardLevel;
        obj["quarryLevel"] = s.quarryLevel;
        obj["theaterLevel"] = s.theaterLevel;
        obj["foundryLevel"] = s.foundryLevel;
        obj["shrineLevel"] = s.shrineLevel;
    obj["saltworksLevel"] = s.saltworksLevel;
    obj["textileLevel"] = s.textileLevel;
        obj["wallLevel"] = s.wallLevel;
        obj["agricultureTech"] = s.agricultureTech;
        obj["industryTech"] = s.industryTech;
        obj["governanceTech"] = s.governanceTech;
        obj["educationTech"] = s.educationTech;
        obj["commerceTech"] = s.commerceTech;
        obj["sanitationTech"] = s.sanitationTech;
        obj["urbanPlanningTech"] = s.urbanPlanningTech;
        obj["civilServiceTech"] = s.civilServiceTech;
        obj["cultureTech"] = s.cultureTech;
        obj["metallurgyTech"] = s.metallurgyTech;
        obj["theologyTech"] = s.theologyTech;
        obj["engineeringTech"] = s.engineeringTech;
        obj["navigationTech"] = s.navigationTech;
        obj["philosophyTech"] = s.philosophyTech;
        obj["logisticsTech"] = s.logisticsTech;
    obj["saltTech"] = s.saltTech;
    obj["bankingTech"] = s.bankingTech;
    obj["textileTech"] = s.textileTech;
        obj["militaryTech"] = s.militaryTech;
        obj["cavalryTech"] = s.cavalryTech;
        obj["armorTech"] = s.armorTech;
        obj["siegeTech"] = s.siegeTech;
        obj["archeryTech"] = s.archeryTech;
        obj["pikeTech"] = s.pikeTech;
        obj["politicsTier1"] = s.politicsTier1;
        obj["politicsTier2"] = s.politicsTier2;
        obj["politicsTier3"] = s.politicsTier3;
        obj["politicsTier4"] = s.politicsTier4;
    obj["politicsTier5"] = s.politicsTier5;
    obj["politicsTier6"] = s.politicsTier6;
        obj["foreignTradeCount"] = s.foreignTradeCount;
        obj["militaryPolicy"] = s.militaryPolicy;
        obj["roadLevel"] = s.roadLevel;
        obj["starvationSeconds"] = s.starvationSeconds;
        obj["policy"] = s.policy;
        obj["lastSavedAt"] = static_cast<qint64>(s.lastSavedAt);
        obj["schemaVersion"] = 5;
        return obj;
    }

    QJsonObject stateToJson() const {
        return stateToJson(state_);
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
        auto getDoubleOptional = [&](const char* key, double& target, double def) {
            if (obj.contains(key) && obj.value(key).isDouble()) target = obj.value(key).toDouble();
            else target = def;
        };
        auto getIntOptional = [&](const char* key, int& target, int def) {
            if (obj.contains(key) && obj.value(key).isDouble()) target = obj.value(key).toInt();
            else target = def;
        };

        if (!getDouble("gold", out.gold)) return false;
        if (!getDouble("food", out.food)) return false;
        if (!getDouble("science", out.science)) return false;
        if (!getDouble("wood", out.wood)) return false;
        if (!getDouble("stone", out.stone)) return false;
        if (!getDouble("culture", out.culture)) return false;
        getDoubleOptional("metal", out.metal, 0.0);
        getDoubleOptional("faith", out.faith, 0.0);
        getDoubleOptional("iron", out.iron, 0.0);
        getDoubleOptional("horses", out.horses, 0.0);
    getDoubleOptional("salt", out.salt, 0.0);
    getDoubleOptional("cloth", out.cloth, 0.0);
        if (!getDouble("population", out.population)) return false;
        if (!getInt("farmers", out.farmers)) return false;
        if (!getInt("craftsmen", out.craftsmen)) return false;
        if (!getInt("researchers", out.researchers)) return false;
        if (!getInt("administrators", out.administrators)) return false;
        getIntOptional("militia", out.militia, 0);
        getIntOptional("swordsmen", out.swordsmen, 0);
        getIntOptional("cavalry", out.cavalry, 0);
        getIntOptional("archers", out.archers, 0);
        getIntOptional("pikemen", out.pikemen, 0);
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
        getIntOptional("foundryLevel", out.foundryLevel, 0);
        getIntOptional("shrineLevel", out.shrineLevel, 0);
    getIntOptional("saltworksLevel", out.saltworksLevel, 0);
    getIntOptional("textileLevel", out.textileLevel, 0);
        getIntOptional("wallLevel", out.wallLevel, 0);
        if (!getInt("agricultureTech", out.agricultureTech)) return false;
        if (!getInt("industryTech", out.industryTech)) return false;
        if (!getInt("governanceTech", out.governanceTech)) return false;
        if (!getInt("educationTech", out.educationTech)) return false;
        if (!getInt("commerceTech", out.commerceTech)) return false;
        if (!getInt("sanitationTech", out.sanitationTech)) return false;
        if (!getInt("urbanPlanningTech", out.urbanPlanningTech)) return false;
        if (!getInt("civilServiceTech", out.civilServiceTech)) return false;
        if (!getInt("cultureTech", out.cultureTech)) return false;
        getIntOptional("metallurgyTech", out.metallurgyTech, 0);
        getIntOptional("theologyTech", out.theologyTech, 0);
        getIntOptional("engineeringTech", out.engineeringTech, 0);
        getIntOptional("navigationTech", out.navigationTech, 0);
        getIntOptional("philosophyTech", out.philosophyTech, 0);
        getIntOptional("logisticsTech", out.logisticsTech, 0);
    getIntOptional("saltTech", out.saltTech, 0);
    getIntOptional("bankingTech", out.bankingTech, 0);
    getIntOptional("textileTech", out.textileTech, 0);
        getIntOptional("militaryTech", out.militaryTech, 0);
        getIntOptional("cavalryTech", out.cavalryTech, 0);
        getIntOptional("armorTech", out.armorTech, 0);
        getIntOptional("siegeTech", out.siegeTech, 0);
        getIntOptional("archeryTech", out.archeryTech, 0);
        getIntOptional("pikeTech", out.pikeTech, 0);
        getIntOptional("politicsTier1", out.politicsTier1, 0);
        getIntOptional("politicsTier2", out.politicsTier2, 0);
        getIntOptional("politicsTier3", out.politicsTier3, 0);
        getIntOptional("politicsTier4", out.politicsTier4, 0);
    getIntOptional("politicsTier5", out.politicsTier5, 0);
    getIntOptional("politicsTier6", out.politicsTier6, 0);
        getIntOptional("foreignTradeCount", out.foreignTradeCount, 0);
        getIntOptional("militaryPolicy", out.militaryPolicy, 0);
        getIntOptional("roadLevel", out.roadLevel, 0);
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

    void generateMap() {
        mapGrid_.resize(MAP_WIDTH);
        for (int x = 0; x < MAP_WIDTH; ++x) {
            mapGrid_[x].resize(MAP_HEIGHT);
        }

        for (int x = 0; x < MAP_WIDTH; ++x) {
            for (int y = 0; y < MAP_HEIGHT; ++y) {
                mapGrid_[x][y].terrain = TerrainType::Plain;
                mapGrid_[x][y].cityId = 0;
            }
        }

        for (int i = 0; i < 15; ++i) {
            int mx = randInt(0, MAP_WIDTH - 1);
            int my = randInt(0, MAP_HEIGHT - 1);
            int msize = randInt(2, 5);
            for (int dx = -msize; dx <= msize; ++dx) {
                for (int dy = -msize; dy <= msize; ++dy) {
                    if (rand01() > 0.6) {
                        int nx = mx + dx;
                        int ny = my + dy;
                        if (nx >= 0 && nx < MAP_WIDTH && ny >= 0 && ny < MAP_HEIGHT) {
                            mapGrid_[nx][ny].terrain = TerrainType::Mountain;
                        }
                    }
                }
            }
        }

        for (int i = 0; i < 30; ++i) {
            int fx = randInt(0, MAP_WIDTH - 1);
            int fy = randInt(0, MAP_HEIGHT - 1);
            int fsize = randInt(2, 6);
            for (int dx = -fsize; dx <= fsize; ++dx) {
                for (int dy = -fsize; dy <= fsize; ++dy) {
                    if (rand01() > 0.5) {
                        int nx = fx + dx;
                        int ny = fy + dy;
                        if (nx >= 0 && nx < MAP_WIDTH && ny >= 0 && ny < MAP_HEIGHT && mapGrid_[nx][ny].terrain == TerrainType::Plain) {
                            mapGrid_[nx][ny].terrain = TerrainType::Forest;
                        }
                    }
                }
            }
        }
    }

    void saveMap() {
        QJsonArray mapData;
        for (int y = 0; y < MAP_HEIGHT; ++y) {
            QJsonArray row;
            for (int x = 0; x < MAP_WIDTH; ++x) {
                row.append(static_cast<int>(mapGrid_[x][y].terrain));
            }
            mapData.append(row);
        }
        QJsonObject root;
        root["map"] = mapData;
        db_.setMeta("map_grid", QJsonDocument(root).toJson(QJsonDocument::Compact).toStdString());
    }

    void loadMap() {
        const std::string raw = db_.getMeta("map_grid");
        if (raw.empty()) {
            generateMap();
            saveMap();
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(raw));
        const QJsonArray mapData = doc.object()["map"].toArray();
        mapGrid_.resize(MAP_WIDTH);
        for (int x = 0; x < MAP_WIDTH; ++x) mapGrid_[x].resize(MAP_HEIGHT);

        for (int y = 0; y < mapData.size() && y < MAP_HEIGHT; ++y) {
            const QJsonArray row = mapData[y].toArray();
            for (int x = 0; x < row.size() && x < MAP_WIDTH; ++x) {
                mapGrid_[x][y].terrain = static_cast<TerrainType>(row[x].toInt());
            }
        }
    }

    void saveEventQueue() {
        QJsonArray events;
        for (const auto& ev : eventQueue_) {
            QJsonObject obj;
            obj["type"] = static_cast<int>(ev.type);
            obj["cityId"] = ev.cityId;
            obj["completionTime"] = ev.completionTime;
            obj["payload"] = ev.payload;
            events.append(obj);
        }
        db_.setMeta("event_queue", QJsonDocument(events).toJson(QJsonDocument::Compact).toStdString());
    }

    void loadEventQueue() {
        eventQueue_.clear();
        const std::string raw = db_.getMeta("event_queue");
        if (raw.empty()) return;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(raw));
        const QJsonArray events = doc.array();
        for (const auto& val : events) {
            const QJsonObject obj = val.toObject();
            eventQueue_.push_back({static_cast<GameEventType>(obj["type"].toInt()), obj["cityId"].toInt(),
                                   obj["completionTime"].toInteger(), obj["payload"].toObject()});
        }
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
        QJsonObject root;
        root["schemaVersion"] = 6;
        root["activeCityId"] = currentCityId_;

        QJsonArray citiesArr;
        const auto cities = db_.listCities();
        for (const auto& city : cities) {
            GameState cs;
            if (!db_.loadCity(city.id, cs)) continue;
            QJsonObject cobj;
            cobj["id"] = city.id;
            cobj["name"] = QString::fromStdString(city.name);
            cobj["gridX"] = city.gridX;
            cobj["gridY"] = city.gridY;
            cobj["state"] = stateToJson(cs);
            citiesArr.append(cobj);
        }
        root["cities"] = citiesArr;

        auto parseMeta = [&](const std::string& key, const QString& outKey) {
            const std::string raw = db_.getMeta(key);
            if (raw.empty()) return;
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(raw), &err);
            if (err.error == QJsonParseError::NoError) {
                if (doc.isArray()) root[outKey] = doc.array();
                else if (doc.isObject()) root[outKey] = doc.object();
                else root[outKey] = QString::fromStdString(raw);
            } else {
                root[outKey] = QString::fromStdString(raw);
            }
        };
        parseMeta("ai_state", "aiState");
        parseMeta("road_links", "roadLinks");
        parseMeta("map_grid", "mapGrid");
        parseMeta("weather_state", "weatherState");
        parseMeta("event_queue", "eventQueue");

        const QJsonDocument doc(root);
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

        const QJsonObject root = doc.object();
        if (root.contains("cities") && root.value("cities").isArray()) {
            const QJsonArray citiesArr = root.value("cities").toArray();
            std::vector<int> ids;
            for (const auto& entry : citiesArr) {
                const QJsonObject cobj = entry.toObject();
                const int id = cobj.value("id").toInt();
                const QString name = cobj.value("name").toString();
                const int gridX = cobj.value("gridX").toInt();
                const int gridY = cobj.value("gridY").toInt();
                if (id <= 0 || name.isEmpty()) continue;
                GameState cs;
                QString err;
                if (!jsonToState(cobj.value("state").toObject(), cs, err)) {
                    QMessageBox::warning(this, "导入失败", err);
                    return;
                }
                db_.upsertCityMeta(id, name.toStdString(), gridX, gridY);
                db_.saveCity(id, cs);
                ids.push_back(id);
            }
            db_.removeCitiesNotIn(ids);
            const int activeId = root.value("activeCityId").toInt(ids.empty() ? 1 : ids.front());
            db_.setActiveCityId(activeId);

            auto setMetaIfExists = [&](const char* key, const char* metaKey) {
                if (!root.contains(key)) return;
                const QJsonValue val = root.value(key);
                QJsonDocument mdoc;
                if (val.isArray()) mdoc = QJsonDocument(val.toArray());
                else if (val.isObject()) mdoc = QJsonDocument(val.toObject());
                else if (val.isString()) {
                    db_.setMeta(metaKey, val.toString().toStdString());
                    return;
                } else {
                    return;
                }
                db_.setMeta(metaKey, mdoc.toJson(QJsonDocument::Compact).toStdString());
            };
            setMetaIfExists("aiState", "ai_state");
            setMetaIfExists("roadLinks", "road_links");
            setMetaIfExists("mapGrid", "map_grid");
            setMetaIfExists("weatherState", "weather_state");
            setMetaIfExists("eventQueue", "event_queue");

            currentCityId_ = db_.activeCityId();
            if (!db_.loadCity(currentCityId_, state_)) {
                state_ = GameState();
            }
            currentCityName_ = db_.cityName(currentCityId_);
            clampState(state_);
            loadMap();
            loadEventQueue();
            loadRoadLinks();
            loadWeather();
            loadAiState();
            reloadCityList();
            refreshUI();
            showInfo("导入成功并已保存");
            return;
        }

        GameState next = state_;
        QString err;
        if (!jsonToState(root, next, err)) {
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
        generateMap();
        eventQueue_.clear();
        initAiState();
        saveAiState();
        roadLinks_.clear();
        saveRoadLinks();
        currentWeather_ = WeatherType::Clear;
        weatherRemainingSec_ = 180;
        saveWeather();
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
