"""The reading decisions and questions for diagram views supported by cREXX."""

from dataclasses import asdict, dataclass


@dataclass(frozen=True)
class View:
    title: str
    family: str
    choose_when: str
    distinguish: str
    questions: tuple

    def describe(self):
        return asdict(self)


VIEWS = {
    "class": View("Class", "Structure", "Explain types, their members and relationships.",
                  "Does the reader need the definition shared by many instances?",
                  ("Which classifiers participate?", "Which features belong to each classifier?",
                   "What relationship joins the types and how is it read?")),
    "object": View("Object", "Structure", "Inspect particular instances and slot values at one moment.",
                   "Does identity or a concrete value matter to the question?",
                   ("Which instance is of which type?", "What value is held in each relevant slot?",
                    "Which instances are linked in this snapshot?")),
    "component": View("Component", "Structure", "Explain dependencies between replaceable software units.",
                      "Is the question about software responsibilities or where software runs?",
                      ("Which component supplies the capability?", "Which component relies on it?",
                       "What dependency crosses a component boundary?")),
    "composite-structure": View("Composite structure", "Structure", "Open a classifier to show its internal roles and wiring.",
                                "Must the reader see inside a single whole?",
                                ("Which classifier owns this structure?", "Which parts collaborate inside it?",
                                 "Which roles or ports does the connector join?")),
    "deployment": View("Deployment", "Structure", "Locate deployed artifacts on execution nodes.",
                       "Does placing software on a particular host change the answer?",
                       ("Which nodes host the system?", "Which artifact is deployed where?",
                        "Which nodes communicate across a connection?")),
    "package": View("Package", "Structure", "Show namespaces, ownership and dependencies across packages.",
                    "Is the boundary an organisational or naming boundary?",
                    ("Which packages divide the model?", "Which package depends on which other package?",
                     "What change could affect a dependent package?")),
    "profile": View("Profile", "Structure", "Explain a domain-specific extension of UML.",
                    "Is the subject the modelling vocabulary itself?",
                    ("What domain concept does the stereotype introduce?", "Which UML metaclass does it extend?",
                     "What information does the extension add?")),
    "use-case": View("Use case", "Behavior", "Explain external actors and their goals for a system.",
                     "Is the reader asking who wants what from the system?",
                     ("Who interacts with the system?", "What goal does each actor pursue?",
                      "What is inside the system boundary?")),
    "activity": View("Activity", "Behavior", "Follow work through actions, decisions and alternative paths.",
                     "Are the steps of a process central, even if the participating objects change?",
                     ("Where does the work begin?", "Which decision changes the path?",
                      "Which actions and outcomes belong to each branch?")),
    "state-machine": View("State machine", "Behavior", "Explain how one entity changes state in response to events.",
                          "Would the same event have different consequences in another state?",
                          ("What is the initial state?", "Which trigger or guard enables a transition?",
                           "What state is reached after the event?")),
    "sequence": View("Sequence", "Interaction", "Trace the order and nesting of messages between participants.",
                     "Must the reader distinguish what was called or returned first?",
                     ("Who starts the interaction?", "Which execution owns the nested call?",
                      "Which reply reaches the original caller?")),
    "communication": View("Communication", "Interaction", "Show which participants collaborate and what travels between them.",
                          "Does the network of participants matter more than a vertical timeline?",
                          ("Which participants are linked?", "What is the first numbered message?",
                           "Who sends and receives the next message?")),
    "interaction-overview": View("Interaction overview", "Interaction", "Follow control flow between whole interactions.",
                                 "Are the steps themselves interactions or references to interactions?",
                                 ("Which interaction starts first?", "What determines the next interaction?",
                                  "Which interaction runs on each alternative?")),
    "timing": View("Timing", "Interaction", "Relate state or value changes to elapsed time on a shared scale.",
                   "Would changing a duration change the answer even if event order stayed the same?",
                   ("Which lifeline or signal is measured?", "When does its value or state change?",
                    "How long does it retain the selected state?")),
}


CHART_VIEWS = {
    "chart-pie": View("Pie chart", "Chart", "Show how categories contribute to one positive total.",
                      "Does the reader need a share of a whole?",
                      ("Which category accounts for the largest share?",
                       "What share and value does a second category represent?")),
    "chart-bar": View("Bar chart", "Chart", "Compare quantities across named categories on a common scale.",
                      "Does the reader need to compare magnitudes across categories?",
                      ("Which category has the highest value?",
                       "What is the difference between two categories in the plotted unit?")),
    "chart-line": View("Line chart", "Chart", "Follow a single measured series through ordered observations.",
                       "Does the order of observations carry the answer?",
                       ("Where does the series peak?", "Between which observations does it fall?")),
}


SELECTION = (
    "What decision will the reader make, and what evidence must the drawing make visible?",
    "Does the answer depend on types, concrete instances, internal parts, software boundaries, hosts or modelling vocabulary?",
    "Is the reader following an actor's goal, a workflow, one object's lifecycle or a collaboration?",
    "Does the decision turn on an operational handoff, reporting authority, calendar dates, strategy, or an enterprise service?",
    "Does the reader need a software system in its surroundings, or the applications and data stores inside it?",
    "Is the reader comparing shares of a whole, quantities across categories, or change through ordered observations?",
    "For a collaboration, do message order, participant links, flow between interactions or elapsed time carry the answer?",
)


BUSINESS_VIEWS = {
    "org-chart": View("Organisation chart", "Organisation", "Trace management and advisory responsibilities.",
                      "Do you need to see who reports to whom?",
                      ("Who manages the selected role?", "Which roles share a manager?", "Which link is advisory?")),
    "gantt": View("Gantt chart", "Schedule", "Locate dated work, milestones and finish-to-start dependencies.",
                  "Do dates and the start or end of work determine the answer?",
                  ("Which tasks overlap?", "What must finish before the milestone?", "Which date marks the handover?")),
    "strategy": View("Strategy", "Strategy", "Organise strategic evidence by a framework's categories or axes.",
                     "Is the decision about market pressure, classifying options or allocating investment?",
                     ("What question does the framework answer?", "Which evidence supports the decision?",
                      "What determines each item's placement?")),
    "archimate": View("ArchiMate", "Enterprise architecture", "Trace services and their realisation in a shared enterprise model.",
                      "Must different stakeholders be able to inspect views of the same architectural elements?",
                      ("Which service is in scope?", "What realises it?", "Which element appears in both views?")),
}
C4_VIEWS = {
    "c4-context": View("C4 system context", "C4", "Show one software system, the people who use it and the external systems it depends on.",
                       "Is the reader deciding who interacts with the system and what it relies on outside its boundary?",
                       ("Who uses the system in scope and for what purpose?",
                        "Which external system performs a different part of the work, and in which direction does the relationship run?",
                        "Which system would the reader open for more detail?")),
    "c4-container": View("C4 container", "C4", "Open one software system to show its applications, data stores and their responsibilities.",
                         "Must the reader know which container owns a responsibility or which dependency crosses the system boundary?",
                         ("Which application performs the work and which application or data store does it depend on?",
                          "Which relationship carries a different responsibility across the system boundary?",
                          "Which software system does this detail open?")),
    "c4-component": View("C4 component", "C4", "Open one container to find the components that implement a responsibility.",
                         "Which collaborating parts sit inside the application?",
                         ("Which component owns the work?", "Which dependency lies outside the container?", "Which component should a maintainer open next?")),
    "c4-code": View("C4 code", "C4", "Trace a component through named implementation symbols.",
                    "Does the reader need actual methods, functions or types to find the implementation?",
                    ("Which symbol is the entry point?", "Which call or type implements the next step?", "Where does a competing path branch?")),
    "c4-landscape": View("C4 system landscape", "C4", "See how several software systems serve people across a landscape.",
                         "Does the reader need a peer system's role as well as the system of interest?",
                         ("Which systems exchange information?", "Who initiates the main interaction?", "Which relationship serves another purpose?")),
    "c4-dynamic": View("C4 dynamic", "C4", "Follow numbered interactions for one scenario across the architecture.",
                       "Does the order of calls or events change the answer?",
                       ("What starts the scenario?", "Which participant receives the next numbered interaction?", "What is the final selected effect?")),
    "c4-deployment": View("C4 deployment", "C4", "Locate running instances of logical software on named deployment nodes.",
                          "Does the reader need to know where a particular instance runs?",
                          ("Which host runs the selected instance?", "What logical application does it realise?", "Which connection crosses a host boundary?")),
}


ALL_VIEWS = {**VIEWS, **BUSINESS_VIEWS, **C4_VIEWS}
SOURCE_KINDS = {*ALL_VIEWS, "graph", "chart"}
