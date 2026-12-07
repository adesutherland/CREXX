# Structural UML source

Start with `uml 1 KIND` and choose the declarations for that kind. Blank
lines and lines whose first word starts with `//` are ignored.

Every positioned element starts with `DIRECTIVE ID X Y`. Coordinates are
whole points from -9999 to 9999 for the top-left corner. An ID can have up to 80 ASCII
letters, digits, underscores or hyphens. Labels and compartment rows use the
remainder of the line. References can precede their declarations.

| Kind | Elements and compartments | Relationships |
| --- | --- | --- |
| `class` | `class ID X Y NAME`, `attribute ID TEXT`, `operation ID TEXT` | `association` (class to class), `generalization` (subclass to superclass) |
| `component` | `component ID X Y NAME`, `interface ID X Y NAME` | `usage`, `realization` (both component to interface) |
| `composite-structure` | `structure ID NAME`, `part ID X Y STRUCTURE ROLE : TYPE` | `connector` (parts in the same structure) |
| `deployment` | `device ID X Y NAME`, `environment ID X Y NAME`, `deployed ID ARTIFACT` | `communication` (deployment target to deployment target) |
| `package` | `package ID X Y NAME` | `import` (public), `access` (private) |
| `profile` | `profile ID X Y NAME`, `package ID X Y NAME`, `stereotype ID X Y PROFILE NAME`, `metaclass ID X Y NAME`, `tag ID TEXT` | `apply` (package to profile), `extension` (stereotype to metaclass) |

Write each relationship as `DIRECTIVE ID SOURCE SIDE TARGET SIDE [LABEL]`.
Sides are `north`, `east`, `south` and `west`. Structure bounds fit the
owned parts. Deployment targets list their deployed artifacts in a compartment.
The profile name qualifies each owned stereotype. The renderer draws straight
relationships at the specified attachments, so adjust coordinates and sides
when changing a composition.

Class diagrams can begin their body with `layout auto`. Then use
`class ID NAME` for the nodes and `DIRECTIVE ID SOURCE TARGET [LABEL]` for
relationships. The dot positioner ranks the measured nodes using the actual
relationships. A superclass is ranked before its subclass. Relationships
attach to the facing sides of the resulting boxes. Those straight lines
can cross other lines or boxes in dense models. Use the coordinate form
above when a particular arrangement is needed.

These views implement the listed notation with measured rectangles,
compartments, labels, and lines. Compartment rows and part types are displayed
as authored text. The reader validates the declaration kinds, unique IDs within
the elements and within the relationships, ownership references, and
relationship endpoint kinds.
