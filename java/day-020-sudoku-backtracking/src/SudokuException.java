/**
 * Day 20 — an operation cannot be carried out by the Sudoku solver
 * (duplicate given, conflicting given, missing given).
 */
public final class SudokuException extends Exception {
    private static final long serialVersionUID = 1L;

    public SudokuException(String message) {
        super(message);
    }
}
