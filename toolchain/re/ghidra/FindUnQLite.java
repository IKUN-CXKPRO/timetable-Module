import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.util.*;

public class FindUnQLite extends GhidraScript {
    public void run() throws Exception {
        String[] keys = {
            "IO error while reading database header",
            "No such Key/Value storage engine",
            "IO error while accessing database page",
            "KV store cursor",
            "unqlite_page",
            "Cannot open the target database",
            "Disk full",
            "unqlite_kv_store",
            "unqlite_kv_fetch"
        };
        PrintWriter w = new PrintWriter(new File("/tmp/unq_xrefs.txt"));
        Listing l = currentProgram.getListing();
        ReferenceManager rm = currentProgram.getReferenceManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        Map<Address, String> fns = new LinkedHashMap<>();

        for (Data d : l.getDefinedData(true)) {
            Object v = d.getValue();
            if (!(v instanceof String)) continue;
            String s = (String) v;
            boolean hit = false;
            for (String k : keys) if (s.contains(k)) { hit = true; break; }
            if (!hit) continue;
            Address a = d.getAddress();
            w.println("DATA " + a + " : " + s.replace("\n", "\\n").substring(0, Math.min(70, s.length())));
            for (Reference r : rm.getReferencesTo(a)) {
                Function f = fm.getFunctionContaining(r.getFromAddress());
                w.println("   REF " + r.getFromAddress() + " " + r.getReferenceType()
                          + " -> " + (f == null ? "?" : f.getEntryPoint() + " " + f.getName()));
                if (f != null) fns.putIfAbsent(f.getEntryPoint(), s);
            }
        }
        w.println("\n=== FUNCTIONS " + fns.size());
        for (Address a : fns.keySet()) w.println("FN " + a + " " + fm.getFunctionAt(a).getName());
        w.close();
        println("unqlite xrefs written, functions=" + fns.size());
    }
}
