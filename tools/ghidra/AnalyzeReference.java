// Analyze the local reference and export metadata only, not the original code.
// @category RE Degeneration
import java.nio.file.Files;
import java.nio.file.Path;
import java.io.BufferedWriter;
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class AnalyzeReference extends GhidraScript {
    @Override public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 2) throw new IllegalArgumentException("Expected seeds TSV and catalog TSV");
        int seeded = 0, conflicts = 0;
        for (String line : Files.readAllLines(Path.of(args[0]))) {
            monitor.checkCancelled();
            String[] p = line.split("\t");
            Address addr = toAddr(Long.decode(p[0]));
            Address last = addr.add(Long.parseLong(p[2]) - 1);
            // Restrict initial disassembly to the archive signature range.
            if (getFunctionAt(addr) == null && getFunctionContaining(addr) == null) {
                try {
                    DisassembleCommand cmd = new DisassembleCommand(addr, new AddressSet(addr, last), true);
                    if (cmd.applyTo(currentProgram, monitor) && getInstructionAt(addr) != null &&
                        createFunction(addr, null) != null) {
                        seeded++;
                    }
                } catch (Exception e) {
                    conflicts++;
                }
            }
        }
        Address entry = toAddr(0x81000cd4L);
        if (getFunctionAt(entry) == null) {
            disassemble(entry);
            createFunction(entry, "module_start");
        }
        println("Functions created from archive seeds: " + seeded + ", exceptions: " + conflicts);
        analyzeChanges(currentProgram);
        int count = 0;
        try (BufferedWriter out = Files.newBufferedWriter(Path.of(args[1]))) {
            out.write("address\tname\tanalysed_body_bytes\n");
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext()) {
                monitor.checkCancelled();
                Function f = it.next();
                out.write(f.getEntryPoint().toString() + "\t" + f.getName() + "\t" + f.getBody().getNumAddresses() + "\n");
                count++;
            }
        }
        println("Function catalog: " + count);
    }
}
