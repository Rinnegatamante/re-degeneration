// Export local-only analysis of functions referring to path format strings.
// @category RE Degeneration
import java.io.BufferedWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.LinkedHashMap;
import java.util.Map;
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;

public class FindPathReferences extends GhidraScript {
    @Override public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 1) throw new IllegalArgumentException("Expected output file");
        long[] anchors = {0x810a7c74L, 0x810a7c94L, 0x810a7cb8L,
                          0x810a7cc8L, 0x810a7cd8L, 0x810a7cf8L,
                          0x810a7d58L, 0x810a7d84L, 0x810a7d90L};
        Map<Address, Function> functions = new LinkedHashMap<>();
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        try (BufferedWriter out = Files.newBufferedWriter(Path.of(args[0]))) {
            for (long value : anchors) {
                Address addr = toAddr(value);
                for (Reference r : getReferencesTo(addr)) {
                    Function f = getFunctionContaining(r.getFromAddress());
                    out.write(addr + " <- " + r.getFromAddress() + " : " +
                              (f == null ? "unknown" : f.getName()) + "\n");
                    if (f != null) functions.put(f.getEntryPoint(), f);
                }
            }
            for (Function f : functions.values()) {
                monitor.checkCancelled();
                DecompileResults result = decompiler.decompileFunction(f, 15, monitor);
                out.write("\n--- " + f.getEntryPoint() + " " + f.getName() + " ---\n");
                if (result.decompileCompleted()) out.write(result.getDecompiledFunction().getC());
            }
        } finally {
            decompiler.dispose();
        }
        println("Functions referencing path anchors: " + functions.size());
    }
}
