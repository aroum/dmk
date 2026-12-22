"use strict";

const LayoutTemplates = (() => {
    // Geometry from keyboards/kabarga/via.json.
    const kabarga = {
        name: "Kabarga DMK", vendorId: "0xCafe", productId: "0x4010", matrix: {rows: 7, cols: 6},
        layouts: {
            labels: ["5-Column (Mini)"],
            keymap: [
                [{"y": 0.13,"x": 3,"c": "#f7f2ea"},"0,3",{"x": 8.25},"3,2"],
                [{"y": -0.75,"x": 2},"0,2",{"x": 1},"0,4",{"x": 6.25},"3,1",{"x": 1},"3,3"],
                [{"y": -0.88,"x": 5},"0,5",{"x": 4.25},"3,0"],
                [{"y": -0.75,"x": 1},"0,1",{"x": 12.25},"3,4"],
                [{"y": -0.87,"c": "#909596"},"0,0\n\n\n0,0",{"x": 14.25},"3,5\n\n\n0,0"],
                [{"y": -0.75,"x": 3,"c": "#f7f2ea"},"1,3",{"x": 8.25},"4,2"],
                [{"y": -0.75,"x": 2},"1,2",{"x": 1,"n": true},"1,4",{"x": 6.25,"n": true},"4,1",{"x": 1},"4,3"],
                [{"y": -0.88,"x": 5},"1,5",{"x": 4.25},"4,0"],
                [{"y": -0.75,"x": 1},"1,1",{"x": 12.25},"4,4"],
                [{"y": -0.87,"c": "#909596"},"1,0\n\n\n0,0",{"x": 14.25},"4,5\n\n\n0,0"],
                [{"y": -0.75,"x": 3,"c": "#f7f2ea"},"2,3",{"x": 8.25},"5,2"],
                [{"y": -0.75,"x": 2},"2,2",{"x": 1},"2,4",{"x": 6.25},"5,1",{"x": 1},"5,3"],
                [{"y": -0.88,"x": 5},"2,5",{"x": 4.25},"5,0"],
                [{"y": -0.75,"x": 1},"2,1",{"x": 12.25},"5,4"],
                [{"y": -0.87,"c": "#909596"},"2,0\n\n\n0,0",{"x": 14.25},"5,5\n\n\n0,0"],
                [{"y": -0.5,"x": 4},"6,3",{"x": 6.25},"6,2"],
                [{"y": -0.88,"x": 5,"n": true},"6,4",{"x": 4.25,"n": true},"6,1"],
                [{"y": -0.87,"x": 6},"6,5",{"x": 2.25},"6,0"],
            ],
        },
    };

    // Geometry from keyboards/hhkb_pro/via.json.
    const hhkb = {
        name: "HHKB Professional", vendorId: "0xCAFE", productId: "0x4014", matrix: {rows: 5, cols: 15},
        layouts: {
            labels: [["Layout","ANSI","JIS"]],
            keymap: [
                ["1,0\nEsc\n\n0,0","1,3\n!\n1\n0,0","1,1\n@\n2\n0,0","1,2\n#\n3\n0,0","1,4\n$\n4\n0,0","1,5\n%\n5\n0,0","1,6\n^\n6\n0,0","1,7\n&\n7\n0,0","1,11\n*\n8\n0,0","1,8\n(\n9\n0,0","1,9\n)\n0\n0,0","1,10\n_\n-\n0,0","1,12\n+\n=\n0,0","1,14\n|\n\\\n0,0","1,13\n~\n`\n0,0"],
                [{"w": 1.5},"2,0\nTab\n\n0,0","2,3\nQ\n\n0,0","2,1\nW\n\n0,0","2,2\nE\n\n0,0","2,4\nR\n\n0,0","2,5\nT\n\n0,0","2,7\nY\n\n0,0","2,11\nU\n\n0,0","2,8\nI\n\n0,0","2,9\nO\n\n0,0","2,10\nP\n\n0,0","2,12\n{\n[\n0,0","2,14\n}\n]\n0,0",{"w": 1.5},"2,13\nDelete\n\n0,0"],
                [{"w": 1.75},"3,0\nCtrl\n\n0,0","3,3\nA\n\n0,0","3,1\nS\n\n0,0","3,2\nD\n\n0,0","0,5\nF\n\n0,0","2,6\nG\n\n0,0","3,7\nH\n\n0,0","3,11\nJ\n\n0,0","3,8\nK\n\n0,0","3,9\nL\n\n0,0","3,10\n:\n;\n0,0","3,12\n\"\n'\n0,0",{"w": 2.25},"3,14\nReturn\n\n0,0"],
                [{"w": 2.25},"0,0\nShift\n\n0,0","0,1\nZ\n\n0,0","0,2\nX\n\n0,0","3,4\nC\n\n0,0","3,5\nV\n\n0,0","3,6\nB\n\n0,0","0,7\nN\n\n0,0","0,11\nM\n\n0,0","0,8\n<\n,\n0,0","0,9\n>\n.\n0,0","0,12\n?\n/\n0,0",{"w": 1.75},"0,14\nShift\n\n0,0","3,13\nFn\n\n0,0"],
                [{"x": 1.5,"w": 1},"0,3\nOption\n\n0,0",{"w": 1.5},"0,4\n⌘\n\n0,0",{"w": 6},"0,6\nSpace\n\n0,0",{"w": 1.5},"0,10\n⌘\n\n0,0",{"w": 1},"0,13\nOption\n\n0,0"],
                [{"y": 1},"4,0\nEsc\n\n0,1","4,3\n1\n\n0,1","4,2\n2\n\n0,1","4,4\n3\n\n0,1","4,5\n4\n\n0,1","4,6\n5\n\n0,1","4,7\n6\n\n0,1","4,11\n7\n\n0,1","4,8\n8\n\n0,1","4,9\n9\n\n0,1","4,10\n0\n\n0,1","4,12\n-\n\n0,1","4,14\n^\n\n0,1","4,13\n¥\n\n0,1","2,13\nBackspace\n\n0,1"],
                [{"w": 1.5},"2,0\nTab\n\n0,1","2,3\nQ\n\n0,1","2,2\nW\n\n0,1","2,4\nE\n\n0,1","2,5\nR\n\n0,1","2,6\nT\n\n0,1","2,7\nY\n\n0,1","2,11\nU\n\n0,1","2,8\nI\n\n0,1","2,9\nO\n\n0,1","2,10\nP\n\n0,1","2,12\n@\n\n0,1","2,14\n[\n\n0,1",{"x": 0.25,"w": 1.25,"h": 2,"x2": -0.25,"w2": 1.5,"h2": 1},"0,13\nEnter\n\n0,1"],
                [{"w": 1.75},"0,0\nCtrl\n\n0,1","0,3\nA\n\n0,1","0,2\nS\n\n0,1","0,4\nD\n\n0,1","0,5\nF\n\n0,1","0,6\nG\n\n0,1","0,7\nH\n\n0,1","0,11\nJ\n\n0,1","0,8\nK\n\n0,1","0,9\nL\n\n0,1","0,10\n;\n\n0,1","0,12\n:\n\n0,1","0,14\n]\n\n0,1"],
                [{"w": 2},"3,0\nShift\n\n0,1","3,3\nZ\n\n0,1","3,2\nX\n\n0,1","3,4\nC\n\n0,1","3,5\nV\n\n0,1","3,6\nB\n\n0,1","3,7\nN\n\n0,1","3,11\nM\n\n0,1","3,8\n,\n\n0,1","3,9\n.\n\n0,1","3,10\n/\n\n0,1","3,12\nRo\n\n0,1","3,14\n↑\n\n0,1","3,13\nShift\n\n0,1"],
                ["4,1\nFn\n\n0,1",{"x": 0.25},"1,1\n半/全\n\n0,1","1,3\nGUI\n\n0,1","0,1\nAlt\n\n0,1","3,1\nMuhenkan\n\n0,1",{"w": 2.5},"1,6\nSpace\n\n0,1","1,11\nHenkan\n\n0,1","1,8\nKana\n\n0,1","1,9\nAlt\n\n0,1","1,10\nFn\n\n0,1",{"x": 0.25},"1,12\n←\n\n0,1","1,14\n↓\n\n0,1","1,13\n→\n\n0,1"],
            ],
        },
    };

    // Geometry from keyboards/nizkoteno/via.json.
    const pncateho = {
        name: "Pncateho DMK", vendorId: "0xCafe", productId: "0x4010", matrix: {rows: 1, cols: 10},
        layouts: {
            keymap: [
                ["0,0","0,1","0,2","0,3"],
                ["0,4","0,5","0,6","0,7"],
                [{"x": 3},"0,8","0,9"],
            ],
        },
    };

    function fromDefinition(definition, name) {
        const board = LayoutModel.fromKle(definition.layouts.keymap, definition);
        board.name = name;
        return board;
    }

    function hhkbLayout(variant) {
        const name = "HHKB " + (variant === 0 ? "ANSI" : "JIS");
        const board = fromDefinition(hhkb, name);
        const legends = hhkb.layouts.keymap.flat().filter((entry) => typeof entry === "string");
        board.keys.forEach((key, index) => {
            const [, primary, secondary] = legends[index].split("\n");
            if (secondary) key.legends[1] = primary || "";
            key.legends[4] = secondary || primary || "";
        });
        board.keys = LayoutModel.visibleKeys(board, {0: variant});
        const {left, width, top} = LayoutModel.bounds(board.keys);
        for (const key of board.keys) {
            key.option = null;
            const side = key.x + key.w / 2 < left + width / 2 ? "L" : "R";
            key.legends[4] = modifierKeyLegend(key.legends[4], side);
            LayoutModel.moveKey(key, key.x, key.y - top);
        }
        board.device.labels = [];
        return board;
    }

    return {
        split42: () => fromDefinition(kabarga, "Split 42"),
        hhkbAnsi: () => hhkbLayout(0),
        hhkbJis: () => hhkbLayout(1),
        pncateho: () => fromDefinition(pncateho, "PNCATEHO"),
    };
})();
