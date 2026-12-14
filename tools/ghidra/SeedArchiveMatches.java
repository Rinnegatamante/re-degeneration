// Import archive-derived names and ARM/Thumb mode hints into the raw RX program.
// @category RE Degeneration
import java.nio.file.Files;
import java.nio.file.Paths;
import java.math.BigInteger;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.lang.Register;
import ghidra.program.model.symbol.SourceType;
import ghidra.program.model.listing.CodeUnit;

public class SeedArchiveMatches extends GhidraScript {
    @Override public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 1) throw new IllegalArgumentException("Expected seeds TSV");
        Register tmode = currentProgram.getProgramContext().getRegister("TMode");
        int count = 0, failures = 0;
        for (String line : Files.readAllLines(Paths.get(args[0]))) {
            monitor.checkCancelled();
            String[] p = line.split("\t");
            Address addr = toAddr(Long.decode(p[0]));
            String name = p[3].replaceAll("[^A-Za-z0-9_.$]", "_");
            if (name.isEmpty() || !currentProgram.getMemory().contains(addr)) continue;
            try {
                if (tmode != null)
                    currentProgram.getProgramContext().setValue(tmode, addr, addr,
                        BigInteger.valueOf(Integer.parseInt(p[1])));
                createLabel(addr, name + "_" + addr.toString(), true, SourceType.ANALYSIS);
                setPlateComment(addr, "Archive signature: " + p[4] + " / " + p[3] +
                    " (" + p[5] + ", " + p[2] + " bytes; verify before relying on identity)");
                count++;
            } catch (Exception e) {
                failures++;
                println(addr + ": " + e);
            }
        }
        println("Archive seeds applied: " + count + ", failures: " + failures);
    }
}
