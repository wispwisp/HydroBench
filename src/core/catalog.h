// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QDate>
#include <QList>
#include <QMap>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

enum class Gender : std::uint8_t { Male, Female };

struct EndSpec
{
    QString thread; // "1/4", "1/2" or "3/4"
    Gender gender = Gender::Female;
    bool nut = false;       // a loose nut: seals with a gasket, not a winding
    bool separable = false; // the item comes apart here at its own union
    friend bool operator==(const EndSpec &, const EndSpec &) = default;
};

struct PortSpec
{
    QString name;     // "in", "out", "side", "outlet-<n>", "cold", "hot"
    QPointF position; // picture units (mm)
    EndSpec end;
};

enum class Mount : std::uint8_t { Line, Manifold, ManifoldEnd, Side, Board, Floor };

inline constexpr double MinSetPoint = 1.5, MaxSetPoint = 6.0; // bar

enum class Valve : std::uint8_t { None, StartsClosed, StartsOpen };

// What catches the riser's dirt: a strainer's mesh can be cleaned or flushed, a meter's is sealed
// in its body.
enum class Mesh : std::uint8_t { None, Cleanable, Flushable, Sealed };

// How the unit schematic draws a part (ADR 0037); None: a plain labelled box.
enum class Symbol : std::uint8_t {
    None,
    BallValve,
    MotorizedValve,
    CheckValve,
    Strainer,
    Meter,
    Spacer,
    Reducer,
    PistonReducer,
    Gauge,
    Arrestor,
    Tee,
    Manifold,
    Cap,
    AirVent,
    Plug
};

struct PartType
{
    QString id, name, description, picture;
    QSizeF size;                         // the picture's view box, mm
    QList<PortSpec> ports;               // catalog order
    bool directional = false;            // an arrow: flow runs from "in" to "out"
    std::optional<double> ratedPressure; // bar; none: never leaks from pressure
    double loss = 0;                     // ζ when open; 0 when water doesn't pass through
    std::optional<double> scale;         // bar, a gauge's full scale
    Mount mount = Mount::Line;
    QString designation;            // "BV", the prefix of placed parts' designations
    std::optional<double> setPoint; // bar, the default; only a reducer has one
    // A handle the user turns, and where it starts; a manifold section's is on each outlet.
    Valve valve = Valve::None;
    bool oneWay = false;   // passes water only along its arrow: a check valve
    bool counts = false;   // counts the litres along its arrow: a meter
    double outletLoss = 0; // ζ from "in" to an outlet with its valve open; manifold sections
    double driveTime = 0;  // s, a motorized valve's: shut this long after the alarm
    Mesh mesh = Mesh::None;
    bool fouls = false;           // dirt from the riser stops it holding its setting
    bool softensKnock = false;    // an arrestor
    bool leakProtection = false;  // the palette's Leak protection group: its own brand selector
    Symbol symbol = Symbol::None; // parts.json "symbol"
    [[nodiscard]] const PortSpec *port(QStringView name) const; // nullptr if absent
};

struct FixtureType
{
    QString id, name, description, picture;
    QSizeF size;
    QList<PortSpec> ports;  // "cold", and "hot" for a mixer
    double flow = 0;        // L/min, design flow (ADR 0014)
    double minPressure = 0; // bar, at the inlet (ADR 0014)
    double pipeLength = 0;  // m, a new pipe's length (F07)
    double tank = 0;        // L, a cistern's: a click refills this much, then its float valve shuts
    bool fastClosing = false; // shuts at once, so the line knocks
};

struct FittingType
{
    QString id, name, description;
    QList<EndSpec> ends;      // threaded ends
    QString pipe;             // pipe-to-thread fittings: the pipe id; otherwise empty
    double ratedPressure = 0; // bar
};

struct ProductSource
{
    QString url; // https:// on one of the brand's domains or a subdomain of one
    QDate accessed;
};

// How much of one material a seal takes, by thread size.
struct SealingUse
{
    QString material; // "flax", "paste", "ptfe-tape", "sealing-thread", "anaerobic-gel"
    QString name;     // shown, translated in context "Catalog": "Flax", "Sealing paste"
    QString unit;     // "g", "m" or "ml"
    QMap<QString, double> perSeal; // "1/4", "1/2", "3/4" → amount one wound thread takes
    bool practical = false;        // no maker publishes it: a practice value
    QList<ProductSource> sources;  // the maker's figure; empty when practical
};

struct SealingType
{
    QString id, name, description;
    QList<SealingUse> uses; // empty for the gasket
};

enum class PipeJoining : std::uint8_t { Welded, Compression, AxialSleeve };

struct PipeType
{
    QString id, name, description;
    double outerDiameter = 0, wall = 0; // mm
    PipeJoining joining = PipeJoining::Welded;
    double ratedPressure = 0; // bar
};

struct PaletteEntry
{
    QString part, fixture; // exactly one is set
    QString purpose;
};

struct PaletteGroup
{
    QString name;
    QList<PaletteEntry> entries;
    bool engineering = false; // listed only while engineering details are on
};

struct Brand
{
    QString name;
    QStringList domains; // the maker's own sites, e.g. "valtec.ru"
};

struct Product
{
    QString brand, series, model, article;
    QString item;                        // a part, fitting, pipe or sealing id
    std::optional<double> ratedPressure; // bar, as its source states
    QList<ProductSource> sources;        // its series' sources
    QString material;                    // a sealing product's use; "" otherwise
    double packAmount = 0;               // a sealing product's pack, in the use's unit
    QString line;                        // a manifold product's "cold" or "hot"; "" for either
};

struct Catalog
{
    QList<PartType> parts;
    QList<FixtureType> fixtures;
    QList<FittingType> fittings;
    QList<SealingType> sealings;
    QList<PipeType> pipes;
    QList<PaletteGroup> palette;
    QList<Brand> brands;
    QList<Product> products;
    [[nodiscard]] const PartType *part(QStringView id) const;       // nullptr if absent
    [[nodiscard]] const FixtureType *fixture(QStringView id) const; // nullptr if absent
};

struct CatalogSources
{
    QByteArray parts, fixtures, connections, palette, products;
};

struct CatalogLoad
{
    Catalog catalog;
    QStringList errors;
};

CatalogLoad loadCatalog(const CatalogSources &sources);
CatalogSources embeddedCatalogSources(); // :/catalog/*.json
// Loaded on first use; a broken embedded catalog is a build defect: qFatal with every error.
const Catalog &embeddedCatalog();
