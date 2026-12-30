// GENERADO por scripts/gen_templates.py — no editar a mano.
#pragma once
#include <utility>
namespace dpx {
struct Template { const char* name; const char* body; };
static const Template TEMPLATES[] = {
  {"clinica", R"DTP(# Clínica médica: médicos, pacientes y citas con roles, flujo de estados y prevención de solapes.
#
#   dpx users add ana examples/clinica.dpx --role admision --password
#   dpx users add doc examples/clinica.dpx --role medico --password
#   dpx users add dir examples/clinica.dpx --role direccion --password
#   dpx run examples/clinica.dpx --backup-every 24
app Clinica
db "clinica.db"

roles admision, medico, direccion

model Medico {
  nombre:       text required minlen(3)
  especialidad: text required
  colegiado:    text unique
  activo:       bool default true

  access {
    read   any
    create direccion
    update direccion
    delete direccion
  }
}

model Paciente {
  nombre:     text required minlen(3)
  documento:  text unique
  telefono:   text
  nacimiento: date
  alergias:   text
  ficha:      text = trim(coalesce(alergias, "Sin alergias registradas"))

  access {
    read   admision, medico, direccion
    create admision, direccion
    update admision, medico, direccion
    delete direccion
  }
}

model Cita {
  paciente:     ref Paciente required on_delete restrict
  medico:       ref Medico required on_delete restrict
  inicio:       datetime required
  fin:          datetime required check fin > inicio message "la hora de fin debe ser posterior al inicio"
  motivo:       text required minlen(3)
  estado:       enum("agendada", "confirmada", "en_consulta", "atendida", "cancelada") default "agendada"
  atendida_en:  text
  notas_medicas: text

  flow estado {
    agendada    -> confirmada, cancelada
    confirmada  -> en_consulta, cancelada
    en_consulta -> atendida
    on atendida set atendida_en = now()
  }

  no_overlap inicio, fin per medico ignoring estado cancelada message "el médico ya tiene otra cita en ese horario"

  access {
    read   admision, medico, direccion
    create admision, direccion
    update admision, medico, direccion
    delete direccion
    enter  en_consulta medico, direccion
    enter  atendida    medico, direccion
    enter  cancelada   admision, direccion
  }
}
)DTP"},
  {"contactos", R"DTP(# Agenda de contactos.
app Agenda
db "agenda.db"

model Contacto {
  nombre:   text required
  telefono: text
  email:    text unique
  empresa:  text
  favorito: bool default false
}
)DTP"},
  {"facturacion", R"DTP(# Facturación PYME y CRM: clientes, facturas y líneas de detalle con borrado en cascada, impuestos y roles.
#
#   dpx users add vta examples/facturacion.dpx --role ventas --password
#   dpx users add con examples/facturacion.dpx --role contabilidad --password
#   dpx users add ger examples/facturacion.dpx --role gerencia --password
#   dpx studio examples/facturacion.dpx --backup-every 24
app Facturacion
db "facturacion.db"

roles ventas, contabilidad, gerencia

model Cliente {
  nombre:    text required minlen(2)
  rnc:       text unique
  email:     text unique
  telefono:  text
  activo:    bool default true
  etiqueta:  text = trim(coalesce(rnc, "Consumidor final"))

  access {
    read   any
    create ventas, gerencia
    update ventas, gerencia
    delete gerencia
  }
}

model Factura {
  cliente:     ref Cliente required on_delete restrict
  numero:      text required unique
  emitida:     date required
  vence:       date required check vence >= emitida message "el vencimiento no puede ser anterior a la emisión"
  plazo_dias:  int = days_between(emitida, vence)
  subtotal:    decimal required min(0)
  impuesto_pct: decimal default 18 min(0) max(30)
  impuesto:    decimal = round(subtotal * impuesto_pct / 100, 2)
  total:       decimal = round(subtotal + impuesto, 2)
  estado:      enum("borrador", "emitida", "pagada", "anulada") default "borrador"
  pagada_en:   date

  flow estado {
    borrador -> emitida, anulada
    emitida  -> pagada, anulada
    on pagada set pagada_en = today()
  }

  access {
    read   any
    create ventas, contabilidad, gerencia
    update ventas, contabilidad, gerencia
    delete gerencia
    enter  pagada  contabilidad, gerencia
    enter  anulada gerencia
  }
}

model Linea {
  factura:     ref Factura required on_delete cascade
  descripcion: text required minlen(2)
  cantidad:    int default 1 min(1)
  precio:      decimal required min(0)
  importe:     decimal = round(cantidad * precio, 2)

  access {
    read   any
    create ventas, contabilidad, gerencia
    update ventas, contabilidad, gerencia
    delete ventas, gerencia
  }
}
)DTP"},
  {"hotel", R"DTP(# Hotel: habitaciones, reservas y limpieza, con roles y permisos.
#
#   dpx users add ana --role recepcion examples/hotel.dpx     (muestra su token una sola vez)
#   dpx run examples/hotel.dpx
app Hotel
db "hotel.db"

roles recepcion, limpieza, gerente      # además de "admin", que siempre puede todo

model Habitacion {
  numero: text required unique
  piso:   int
  tarifa: decimal required min(0)

  access {
    read   any                          # cualquier usuario con sesión
    create gerente
    update gerente
    delete gerente
  }
}

model Reserva {
  habitacion: ref Habitacion required
  huesped:    text required minlen(2)
  entrada:    date required
  salida:     date required check salida > entrada message "la salida debe ser posterior a la entrada"
  estado:     enum("reservada", "en casa", "finalizada", "cancelada") default "reservada"

  flow estado {
    reservada -> "en casa", cancelada
    "en casa" -> finalizada
  }

  # Una habitación no puede tener dos reservas que se solapen (salida y entrada el mismo día sí se permiten).
  # Las canceladas no cuentan: liberan la habitación.
  no_overlap entrada, salida per habitacion ignoring estado cancelada message "la habitación ya está reservada en esas fechas"

  access {
    read   any
    create recepcion, gerente
    update recepcion, gerente
    delete gerente
    enter  cancelada gerente            # solo el gerente puede cancelar
  }
}

model Limpieza {
  habitacion: ref Habitacion required
  fecha:      date required
  tarea:      text required
  hecha:      bool default false

  unique (habitacion, fecha, tarea)     # la misma tarea no se repite el mismo día en la misma habitación

  access {
    read   any
    create limpieza, gerente
    update limpieza, gerente
    delete gerente
  }
}
)DTP"},
  {"inventario", R"DTP(# Inventario — control de productos y proveedores.
# Ejecuta:  dpx run examples/inventario.dpx
app Inventario
db "inventario.db"

model Producto {
  nombre: text required minlen(2) maxlen(80)
  sku:    text unique
  precio: decimal required min(0)
  stock:  int default 0 min(0)
  activo: bool default true
}

model Proveedor {
  nombre:   text required
  telefono: text
  email:    text unique
}
)DTP"},
  {"pedidos", R"DTP(# Pedidos con flujo de estados y acciones automáticas.
# Ejecuta:  dpx run examples/pedidos.dpx
app Pedidos
db "pedidos.db"

model Pedido {
  cliente:    text required minlen(2)
  total:      decimal required min(0)
  estado:     enum("nuevo", "pagado", "enviado", "entregado", "cancelado") default "nuevo"
  creado:     date
  pagado_en:  date
  enviado_en: date

  # Solo se permiten estas transiciones; "entregado" y "cancelado" son finales.
  flow estado {
    nuevo   -> pagado, cancelado
    pagado  -> enviado, cancelado
    enviado -> entregado

    on nuevo   set creado     = today()
    on pagado  set pagado_en  = today()
    on enviado set enviado_en = today()
  }

  check enviado_en == null or pagado_en != null message "no se puede enviar un pedido sin pago"
}
)DTP"},
  {"reservas", R"DTP(# Reservas de hotel: reglas de validación (check) y campos calculados.
# Ejecuta:  dpx run examples/reservas.dpx
app Reservas
db "reservas.db"

model Reserva {
  huesped:      text required minlen(2)
  inicio:       date required
  fin:          date required check fin > inicio message "la salida debe ser posterior a la entrada"
  noches:       int required min(1)
  precio_noche: decimal required min(0)
  descuento:    decimal default 0 check descuento >= 0 and descuento <= 50 message "el descuento va de 0 a 50"

  # Campos calculados: no se guardan ni se envían; se calculan al responder.
  subtotal:     decimal = noches * precio_noche
  total:        decimal = round(subtotal * (1 - descuento / 100), 2)
  etiqueta:     text = upper(huesped) + " (" + inicio + ")"
  vip:          bool = total > 1000

  # Regla del modelo (en una línea nueva).
  check noches <= 365 message "máximo 365 noches por reserva"
}
)DTP"},
  {"tareas", R"DTP(# Lista de tareas con prioridad.
app Tareas
db "tareas.db"

model Tarea {
  titulo:      text required minlen(3) maxlen(120)
  descripcion: text
  prioridad:   int default 2 min(1) max(3)   # 1 = alta, 3 = baja
  hecha:       bool default false
}
)DTP"},
  {"tienda", R"DTP(# Tienda: clientes, productos y pedidos (relaciones, enum y fechas).
# Ejecuta:  dpx run examples/tienda.dpx
app Tienda
db "tienda.db"

model Cliente {
  nombre:   text required minlen(2)
  email:    text unique
  telefono: text
  alta:     date
}

model Producto {
  nombre: text required
  precio: decimal required min(0)
  stock:  int default 0 min(0)
}

model Pedido {
  cliente:  ref Cliente required        # selector de clientes en el panel
  producto: ref Producto required
  cantidad: int default 1 min(1)
  estado:   enum("nuevo", "pagado", "enviado", "cancelado") default "nuevo"
  entrega:  datetime
}
)DTP"},
};
}  // namespace dpx
