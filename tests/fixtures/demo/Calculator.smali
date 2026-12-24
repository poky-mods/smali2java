.class public Ldemo/Calculator;
.super Ljava/lang/Object;
.source "Calculator.java"

.field private base:I


# direct methods
.method public constructor <init>(I)V
    .registers 2

    invoke-direct {p0}, Ljava/lang/Object;-><init>()V

    iput p1, p0, Ldemo/Calculator;->base:I

    return-void
.end method


# virtual methods
.method public add(II)I
    .registers 3

    add-int v0, p1, p2
    return v0
.end method

.method public sumTo(I)I
    .registers 4

    const/4 v0, 0x0
    const/4 v1, 0x0

    :goto_loop
    if-le v1, p1, :cond_done

    add-int v0, v0, v1
    add-int/lit8 v1, v1, 0x1
    goto :goto_loop

    :cond_done
    return v0
.end method

.method public safeParse(Ljava/lang/String;)I
    .registers 3

    :try_start_0
    invoke-static {p1}, Ljava/lang/Integer;->parseInt(Ljava/lang/String;)I
    move-result v0
    :try_end_0
    .catch Ljava/lang/NumberFormatException; {:try_start_0 .. :try_end_0} :catch_0

    return v0

    :catch_0
    move-exception v0
    const/4 v0, 0x0
    return v0
.end method
