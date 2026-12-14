// Populate the linked RW and BSS segments; seed module entry and native imports.
// @category RE Degeneration
import java.io.InputStream;
import java.math.BigInteger;
import java.nio.file.Files;
import java.nio.file.Path;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.lang.Register;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class MapVitaSegments extends GhidraScript {
    @Override public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 5)
            throw new IllegalArgumentException("Expected RW file, RW base, RW file size, RW memory size, imports TSV");
        Path rwPath = Path.of(args[0]);
        long base = Long.decode(args[1]);
        long filesz = Long.decode(args[2]);
        long memsz = Long.decode(args[3]);
        if (Files.size(rwPath) != filesz || memsz < filesz)
            throw new IllegalArgumentException("RW segment size mismatch");
        Memory mem = currentProgram.getMemory();
        MemoryBlock rx = mem.getBlock(toAddr(0x81000000L));
        rx.setName("RX");
        rx.setRead(true);
        rx.setWrite(false);
        rx.setExecute(true);
        try (InputStream input = Files.newInputStream(rwPath)) {
            MemoryBlock rw = mem.createInitializedBlock("RW", toAddr(base), input,
                filesz, monitor, false);
            rw.setRead(true);
            rw.setWrite(true);
            rw.setExecute(false);
        }
        if (memsz > filesz) {
            MemoryBlock bss = mem.createUninitializedBlock("BSS", toAddr(base+filesz),
                memsz-filesz, false);
            bss.setRead(true);
            bss.setWrite(true);
            bss.setExecute(false);
        }
        Register mode = currentProgram.getProgramContext().getRegister("TMode");
        int count = 0, skipped = 0;
        for (String line : Files.readAllLines(Path.of(args[4]))) {
            monitor.checkCancelled();
            String[] p = line.split("\t");
            Address addr = toAddr(Long.decode(p[0]));
            if (!mem.contains(addr)) {
                skipped++;
                continue;
            }
            String name = p[2].replaceAll("[^A-Za-z0-9_.$]", "_");
            if (name.isEmpty()) continue;
            boolean code = p[3].equals("entry") || p[3].equals("functions");
            if (code && mode != null)
                currentProgram.getProgramContext().setValue(mode, addr, addr,
                    BigInteger.valueOf(Integer.parseInt(p[1])));
            createLabel(addr, name + "_" + addr.toString(), true, SourceType.ANALYSIS);
            if (p[3].equals("entry")) {
                addEntryPoint(addr);
            }
            count++;
        }
        println("Native import and entry labels: " + count + ", unmapped: " + skipped);
        println("Mapped " + filesz + " initialized RW bytes and " + (memsz-filesz) + " BSS bytes");
    }
}
