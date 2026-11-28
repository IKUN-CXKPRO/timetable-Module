import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import java.io.*;
import java.util.*;

public class DumpBlobRefs extends GhidraScript {
    public void run() throws Exception {
        Memory mem = currentProgram.getMemory();
        FunctionManager fm = currentProgram.getFunctionManager();
        PrintWriter w = new PrintWriter(new File("/tmp/blob_refs.txt"));
        long lo = 0x0CB00000L, hi = 0x0CE00000L;
        Map<Address, Integer> hits = new HashMap<>();
        for (Address a = mem.getMinAddress(); a != null && a.compareTo(mem.getMaxAddress()) < 0; a = a.add(4)) {
            try {
                long v = mem.getInt(a) & 0xFFFFFFFFL;
                if (v >= lo && v < hi) {
                    Function f = fm.getFunctionContaining(a);
                    Address key = f == null ? null : f.getEntryPoint();
                    w.println("LIT " + a + " -> 0x" + Long.toHexString(v) + " fn=" + (key == null ? "?" : key.toString()));
                    if (key != null) hits.merge(key, 1, Integer::sum);
                }
            } catch (Exception e) { }
        }
        w.println("\n=== TOP FUNCTIONS");
        hits.entrySet().stream().sorted((x,y)->y.getValue()-x.getValue()).limit(12)
            .forEach(e -> { try { w.println(e.getKey() + " count=" + e.getValue() + " " + fm.getFunctionAt(e.getKey()).getName()); } catch (Exception ex) {} });
        w.close();
        println("blob refs dumped, funcs=" + hits.size());
    }
}
