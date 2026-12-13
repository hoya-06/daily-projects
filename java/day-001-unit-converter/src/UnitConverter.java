import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Day 1 — the conversion core of the unit converter.
 *
 * <p>Every unit is described by its linear relation to the base unit of its
 * category: {@code base = value * factor + offset}. That single formula covers
 * plain scaling (length, mass, volume) and the shifted temperature scales, so
 * the conversion path itself stays free of special cases.
 *
 * <p>The class is stateless and pure: it never reads from or writes to the
 * console, which keeps it directly testable and lets {@link Main} own all I/O.
 */
public final class UnitConverter {

    /** The categories a unit can belong to. */
    public enum Category {
        LENGTH("length"),
        MASS("mass"),
        TEMPERATURE("temperature"),
        VOLUME("volume");

        private final String label;

        Category(String label) {
            this.label = label;
        }

        public String label() {
            return label;
        }

        static Category fromLabel(String text) {
            String key = text.trim().toLowerCase(Locale.ROOT);
            for (Category category : values()) {
                if (category.label.equals(key)) {
                    return category;
                }
            }
            throw new ConversionException(
                    "Unknown category '" + text + "'. Known categories: " + labels() + ".");
        }

        static String labels() {
            List<String> names = new ArrayList<>();
            for (Category category : values()) {
                names.add(category.label);
            }
            return String.join(", ", names);
        }
    }

    /** Immutable description of one unit: {@code base = value * factor + offset}. */
    public record Unit(String symbol, Category category, double factor, double offset) {
        @Override
        public String toString() {
            return symbol;
        }
    }

    /** Thrown when a conversion request cannot be carried out. */
    public static final class ConversionException extends IllegalArgumentException {
        private static final long serialVersionUID = 1L;

        public ConversionException(String message) {
            super(message);
        }
    }

    private static final Map<String, Unit> UNITS = new LinkedHashMap<>();
    private static final Map<String, String> ALIASES = new HashMap<>();

    private UnitConverter() {
        // utility class
    }

    static {
        // Length — base unit: metre
        add(new Unit("mm", Category.LENGTH, 0.001, 0.0));
        add(new Unit("cm", Category.LENGTH, 0.01, 0.0));
        add(new Unit("m", Category.LENGTH, 1.0, 0.0));
        add(new Unit("km", Category.LENGTH, 1000.0, 0.0));
        add(new Unit("in", Category.LENGTH, 0.0254, 0.0));
        add(new Unit("ft", Category.LENGTH, 0.3048, 0.0));
        add(new Unit("yd", Category.LENGTH, 0.9144, 0.0));
        add(new Unit("mi", Category.LENGTH, 1609.344, 0.0));

        // Mass — base unit: kilogram
        add(new Unit("mg", Category.MASS, 1e-6, 0.0));
        add(new Unit("g", Category.MASS, 1e-3, 0.0));
        add(new Unit("kg", Category.MASS, 1.0, 0.0));
        add(new Unit("t", Category.MASS, 1000.0, 0.0));
        add(new Unit("oz", Category.MASS, 0.028349523125, 0.0));
        add(new Unit("lb", Category.MASS, 0.45359237, 0.0));

        // Temperature — base unit: kelvin
        add(new Unit("k", Category.TEMPERATURE, 1.0, 0.0));
        add(new Unit("c", Category.TEMPERATURE, 1.0, 273.15));
        add(new Unit("f", Category.TEMPERATURE, 5.0 / 9.0, 255.37222222222223));

        // Volume — base unit: litre
        add(new Unit("ml", Category.VOLUME, 0.001, 0.0));
        add(new Unit("l", Category.VOLUME, 1.0, 0.0));
        add(new Unit("gal", Category.VOLUME, 3.785411784, 0.0));
        add(new Unit("cup", Category.VOLUME, 0.2365882365, 0.0));

        // Friendly spellings accepted in addition to the symbols above.
        ALIASES.put("millimeter", "mm");
        ALIASES.put("millimetre", "mm");
        ALIASES.put("centimeter", "cm");
        ALIASES.put("centimetre", "cm");
        ALIASES.put("meter", "m");
        ALIASES.put("metre", "m");
        ALIASES.put("kilometer", "km");
        ALIASES.put("kilometre", "km");
        ALIASES.put("inch", "in");
        ALIASES.put("foot", "ft");
        ALIASES.put("feet", "ft");
        ALIASES.put("yard", "yd");
        ALIASES.put("mile", "mi");
        ALIASES.put("milligram", "mg");
        ALIASES.put("gram", "g");
        ALIASES.put("kilogram", "kg");
        ALIASES.put("tonne", "t");
        ALIASES.put("ton", "t");
        ALIASES.put("ounce", "oz");
        ALIASES.put("pound", "lb");
        ALIASES.put("kelvin", "k");
        ALIASES.put("celsius", "c");
        ALIASES.put("centigrade", "c");
        ALIASES.put("fahrenheit", "f");
        ALIASES.put("milliliter", "ml");
        ALIASES.put("millilitre", "ml");
        ALIASES.put("liter", "l");
        ALIASES.put("litre", "l");
        ALIASES.put("gallon", "gal");
    }

    private static void add(Unit unit) {
        UNITS.put(unit.symbol(), unit);
    }

    /* ------------------------------------------------------------------ */
    /* Units                                                              */
    /* ------------------------------------------------------------------ */

    /**
     * Returns the canonical symbol for {@code name}: case and surrounding
     * spaces are ignored, friendly names and their plurals are mapped to the
     * symbol ("Kilometers" → "km").
     */
    public static String normalizeUnit(String name) {
        if (name == null) {
            throw new ConversionException("Unit must be text.");
        }
        String key = name.trim().toLowerCase(Locale.ROOT);
        if (key.isEmpty()) {
            throw new ConversionException("Unit name is empty.");
        }
        if (ALIASES.containsKey(key)) {
            return ALIASES.get(key);
        }
        // Accept plurals of the friendly names: "kilometers" → "kilometer" → "km".
        if (key.endsWith("s") && ALIASES.containsKey(key.substring(0, key.length() - 1))) {
            return ALIASES.get(key.substring(0, key.length() - 1));
        }
        return key;
    }

    /** Returns the unit described by {@code name}, or throws if it is unknown. */
    public static Unit unitOf(String name) {
        String symbol = normalizeUnit(name);
        Unit unit = UNITS.get(symbol);
        if (unit == null) {
            throw new ConversionException(
                    "Unknown unit '" + name + "'. Known units: " + knownSymbols() + ".");
        }
        return unit;
    }

    /** Returns the unit symbols of {@code category} in alphabetical order. */
    public static List<String> unitsIn(Category category) {
        if (category == null) {
            throw new ConversionException("Category must be given.");
        }
        List<String> symbols = new ArrayList<>();
        for (Unit unit : UNITS.values()) {
            if (unit.category() == category) {
                symbols.add(unit.symbol());
            }
        }
        symbols.sort(null);
        return symbols;
    }

    /** Returns the category of the unit {@code name} belongs to. */
    public static Category categoryOf(String name) {
        return unitOf(name).category();
    }

    private static String knownSymbols() {
        List<String> symbols = new ArrayList<>(UNITS.keySet());
        symbols.sort(null);
        return String.join(", ", symbols);
    }

    /* ------------------------------------------------------------------ */
    /* Values                                                             */
    /* ------------------------------------------------------------------ */

    /**
     * Parses a decimal number from text. Scientific notation is accepted;
     * NaN, infinities, hex floats and type suffixes are not.
     */
    public static double parseValue(String raw) {
        if (raw == null) {
            throw new ConversionException("Value must be given as text.");
        }
        String text = raw.trim();
        if (text.isEmpty()) {
            throw new ConversionException("Value is empty.");
        }
        if (!text.matches("[+-]?(\\d+(\\.\\d*)?|\\.\\d+)([eE][+-]?\\d+)?")) {
            throw new ConversionException("'" + raw + "' is not a number.");
        }
        double value = Double.parseDouble(text);
        if (!Double.isFinite(value)) {
            throw new ConversionException("Value must be a finite number.");
        }
        return value;
    }

    /**
     * Formats {@code value} with {@code precision} significant digits, without
     * exponent-padding artefacts and without a negative zero.
     */
    public static String formatValue(double value, int precision) {
        if (precision < 1) {
            throw new ConversionException("Precision must be at least 1.");
        }
        if (!Double.isFinite(value)) {
            throw new ConversionException("Value must be a finite number.");
        }
        String raw = String.format(Locale.ROOT, "%." + precision + "g", value);

        String mantissa = raw;
        String exponent = "";
        int e = raw.indexOf('e');
        if (e >= 0) {
            mantissa = raw.substring(0, e);
            exponent = raw.substring(e);
        }
        if (mantissa.contains(".")) {
            mantissa = mantissa.replaceAll("0+$", "");
            if (mantissa.endsWith(".")) {
                mantissa = mantissa.substring(0, mantissa.length() - 1);
            }
        }
        String text = mantissa + exponent;
        if (text.equals("-0") || text.equals("-0.0")) {
            return "0";
        }
        return text;
    }

    /* ------------------------------------------------------------------ */
    /* Conversion                                                          */
    /* ------------------------------------------------------------------ */

    /**
     * Converts {@code value} from one unit to another of the same category.
     *
     * @throws ConversionException for unknown units, mixed categories, a
     *     non-finite value, or a temperature below absolute zero
     */
    public static double convert(double value, String fromUnit, String toUnit) {
        if (!Double.isFinite(value)) {
            throw new ConversionException("Value must be a finite number.");
        }
        Unit from = unitOf(fromUnit);
        Unit to = unitOf(toUnit);
        if (from.category() != to.category()) {
            throw new ConversionException(
                    "Cannot convert " + from.symbol() + " (" + from.category().label() + ")"
                            + " to " + to.symbol() + " (" + to.category().label() + ").");
        }

        double base = value * from.factor() + from.offset();
        if (from.category() == Category.TEMPERATURE && base < 0.0) {
            throw new ConversionException("Temperature is below absolute zero.");
        }
        return (base - to.offset()) / to.factor();
    }

    /** Converts and formats in one step, e.g. {@code "10 km = 6.21371 mi"}. */
    public static String convertText(String rawValue, String fromUnit, String toUnit, int precision) {
        double value = parseValue(rawValue);
        double result = convert(value, fromUnit, toUnit);
        return formatValue(value, precision) + " " + normalizeUnit(fromUnit) + " = "
                + formatValue(result, precision) + " " + normalizeUnit(toUnit);
    }
}
