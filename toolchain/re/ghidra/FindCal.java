import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.util.*;

public class FindCal extends GhidraScript {
    public void run() throws Exception {
        String[] keys = {
            "db_calendars_write", "db_calendars_read", "c_data", "calendar.db",
            "calendar_count_key", "%ld_data", "PB encode failed", "Write data failed",
            "No calendar data", "draw_detail_description"
        };
        PrintWriter w = new PrintWriter(new File("/tmp/cal_xrefs.txt"));
        Listing l = currentProgram.getListing();
        ReferenceManager rm = currentProgram.getReferenceManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        Set<Address> fns = new LinkedHashSet<>();

        for (Data d : l.getDefinedData(true)) {
            Object v = d.getValue();
            if (!(v instanceof String)) continue;
            String s = (String) v;
            boolean hit = false;
            for (String k : keys) if (s.contains(k)) { hit = true; break; }
            if (!hit) continue;
            Address a = d.getAddress();
            w.println("DATA " + a + " : " + s.replace("\n", "\\n"));
            for (Reference r : rm.getReferencesTo(a)) {
                Function f = fm.getFunctionContaining(r.getFromAddress());
                w.println("   REF " + r.getFromAddress() + " type=" + r.getReferenceType()
                          + " -> " + (f == null ? "?" : f.getEntryPoint() + " " + f.getName()));
                if (f != null) fns.add(f.getEntryPoint());
            }
        }
        w.println("\n=== FUNCTIONS " + fns.size());
        for (Address a : fns) w.println("FN " + a + " " + fm.getFunctionAt(a).getName());
        w.close();

        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        PrintWriter out = new PrintWriter(new File("/tmp/cal_decomp.txt"));
        for (Address a : fns) {
            Function f = fm.getFunctionAt(a);
            out.println("\n/* ===== " + a + " " + f.getName() + " ===== */");
            DecompileResults r = di.decompileFunction(f, 90, monitor);
            if (r != null && r.decompileCompleted()) out.println(r.getDecompiledFunction().getC());
            else out.println("// decompile failed");
        }
        out.close();
        println("cal xrefs+decomp written, functions=" + fns.size());
    }
}
